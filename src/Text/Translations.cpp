#include "hxef/Text.h"

#include "hxef/Ini.h"
#include "hxef/Log.h"
#include "hxef/PresetKeys.h"
#include "Text/FileText.h"
#include "Text/Lines.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <initializer_list>
#include <ios>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// The language files, 1 per language, <Options::textFolder><code>.ini. Each
// holds the plugin's lines and the library's, which the plugin's build joins
// from both sources, see xmake/texts.lua. 1 KEY=text line per sentence, each
// key looked up in both en.ini's, and the plugin's en.ini explains the rules.
// A plugin with presets ships the library's lines of the Preset rows too, a
// third table, which a plugin without them neither reads nor counts.
// A language's file is read the first time an sLanguage value needs it, once
// per value as written, and each line it cannot use stays English with a
// warning in the main log, so no text reaches std::vformat with a slot it
// cannot fill.
namespace hxef::Text
{
	namespace
	{
		// -------------------------------------------------------------------
		// Reading a file
		// -------------------------------------------------------------------

		// A bigger file is no language file.
		constexpr std::uintmax_t MOST_BYTES = 1024 * 1024;

		// sLanguage names a file only with a to z and 0 to 9, up to 8, so it
		// can never point outside the folder.
		constexpr std::size_t MOST_CODE = 8;

		// The main log names this many faults of a file, then counts the rest.
		constexpr std::size_t MOST_FAULTS = 20;

		// What [Layout] may set, see Fit.cpp.
		constexpr std::size_t LINE_WIDTH_LOW = 10;
		constexpr std::size_t LINE_WIDTH_HIGH = 100;
		constexpr std::size_t ROW_LINES_LOW = 5;
		constexpr std::size_t ROW_LINES_HIGH = 20;

		using IniText::SameName;
		using IniText::Trimmed;

		// The whole file, or false when any of it cannot be read.
		bool ReadWhole(const std::string& a_file, std::uintmax_t a_size, std::string& a_bytes)
		{
			std::ifstream file{ a_file, std::ios::binary };
			a_bytes.resize(static_cast<std::size_t>(a_size));
			return file && file.read(a_bytes.data(), static_cast<std::streamsize>(a_size)) &&
			       file.gcount() == static_cast<std::streamsize>(a_size);
		}

		// -------------------------------------------------------------------
		// A language's table
		// -------------------------------------------------------------------

		// Every line of a_table's en.ini in order: the plugin's, from its
		// Keys.h, or the library's own.
		std::span<const EnglishLine> EnglishOf(Table a_table)
		{
			switch (a_table) {
			case Table::kCore:
				return CORE_ENGLISH;
			case Table::kPresets:
				return PRESETS_ENGLISH;
			case Table::kPlugin:
				break;
			}
			return PluginEnglish();
		}

		// The place of a_table's lines in a Language.
		constexpr std::size_t IndexOf(Table a_table)
		{
			return static_cast<std::size_t>(a_table);
		}

		// How many tables there are, and those a file is read and counted
		// for: the Preset rows' only for a plugin with presets.
		constexpr std::size_t TABLES = 3;

		std::span<const Table> TablesRead()
		{
			static constexpr Table all[]{ Table::kPlugin, Table::kCore, Table::kPresets };
			return std::span{ all }.first(Given().presets ? 3 : 2);
		}

		// 1 language's lines. Built once and never freed, and nothing in it
		// changes once it is shown, so a text Pick hands out stays good to
		// the end of the game, from any thread.
		struct Language
		{
			std::string                             setting;  // sLanguage as read, to see it change
			std::string                             code;     // lowercased
			std::array<std::vector<const char*>, TABLES> lines;  // by IndexOf, 1 per key of that en.ini
			std::array<std::vector<std::string>, TABLES> texts;  // the file's lines the lines point into
			std::size_t                             lineWidth = 0;
			std::size_t                             rowLines = 0;
		};

		// What a file gave, before it becomes a table. given and where have
		// 1 entry per key of each en.ini, by IndexOf.
		struct Read
		{
			std::array<std::vector<std::optional<std::string>>, TABLES> given;
			std::array<std::vector<std::size_t>, TABLES>                where;  // the line a key came on, 0 for none
			std::vector<std::string>                               faults;
		};

		// A [Layout] number, clamped, see Fit.cpp. An empty one sets nothing.
		void ReadLayout(std::string_view a_name, std::string_view a_value, std::size_t a_low, std::size_t a_high,
			std::size_t& a_into, std::string_view a_where, Read& a_read)
		{
			if (a_value.empty()) {
				return;
			}
			std::size_t number = 0;
			const auto [end, error] = std::from_chars(a_value.data(), a_value.data() + a_value.size(), number);
			if (error != std::errc{} || end != a_value.data() + a_value.size()) {
				a_read.faults.push_back(std::format("{:s}[Layout] {:s} {:s} is no whole number, so {:s} skips it.", a_where, a_name, a_value, Name()));
				return;
			}
			a_into = std::clamp(number, a_low, a_high);
			if (a_into != number) {
				a_read.faults.push_back(std::format("{:s}[Layout] {:s} {:s} is {:s} than {:d}, so {:s} takes {:d}.", a_where, a_name, a_value,
					number > a_high ? "more" : "less", a_into, Name(), a_into));
			}
		}

		// Every line of a file's text into a_language and a_read, each key
		// looked up in the plugin's en.ini, then in the library's.
		void ReadLines(std::string_view a_text, std::string_view a_name, Language& a_language, Read& a_read)
		{
			std::string_view section;
			std::size_t      number = 0;
			for (std::size_t start = 0; start <= a_text.size();) {
				auto end = a_text.find('\n', start);
				end = end == std::string_view::npos ? a_text.size() : end;
				auto line = a_text.substr(start, end - start);
				start = end + 1;
				number++;
				line = Trimmed(line.ends_with('\r') ? line.substr(0, line.size() - 1) : line);
				if (line.empty() || line.front() == ';' || line.front() == '#') {
					continue;
				}
				const auto where = std::format("{:s} line {:d}: ", a_name, number);
				const auto equals = line.find('=');
				if (line.front() == '[' && line.find(']') != std::string_view::npos) {
					section = Trimmed(line.substr(1, line.find(']') - 1));
					continue;
				}
				if (line.front() == '[' || equals == std::string_view::npos || equals == 0) {
					a_read.faults.push_back(where + std::format("this line is no KEY=text, [section] or ; comment, so {:s} skips it.", Name()));
					continue;
				}
				const auto name = Trimmed(line.substr(0, equals));
				const auto text = Trimmed(line.substr(equals + 1));
				if (SameName(section, "Layout") && SameName(name, "LineWidth")) {
					ReadLayout("LineWidth", text, LINE_WIDTH_LOW, LINE_WIDTH_HIGH, a_language.lineWidth, where, a_read);
					continue;
				}
				if (SameName(section, "Layout") && SameName(name, "RowLines")) {
					ReadLayout("RowLines", text, ROW_LINES_LOW, ROW_LINES_HIGH, a_language.rowLines, where, a_read);
					continue;
				}
				// The build refuses a key both en.ini's have, so 1 table at most
				// knows it.
				std::optional<Key> key;
				for (const auto table : TablesRead()) {
					key = key ? key : KeyOf(name, table);
				}
				if (!key) {
					a_read.faults.push_back(std::format("{:s}{:s} is no key of {:s} {:s}, maybe one an older {:s} had.", where, name,
						Name(), PluginVersion(), Name()));
					continue;
				}
				const auto keyName = EnglishOf(key->table)[key->index].name;
				auto&      given = a_read.given[IndexOf(key->table)][key->index];
				auto&      at = a_read.where[IndexOf(key->table)][key->index];
				if (at != 0) {
					a_read.faults.push_back(std::format("{:s}{:s} comes again, so line {:d} does not count.", where, keyName, at));
				}
				at = number;
				given.reset();
				// An empty text is a line not translated yet.
				if (text.empty()) {
					continue;
				}
				if (const auto why = SlotFault(text, *key)) {
					a_read.faults.push_back(std::format("{:s}{:s} {:s}, so it stays English.", where, keyName, *why));
					continue;
				}
				given.emplace(text);
			}
		}

		// sLanguage as the main log names it: its code, or the value as read
		// where that differs.
		std::string Named(const Language& a_language)
		{
			if (a_language.setting.empty()) {
				return "empty";
			}
			return a_language.setting == a_language.code ? a_language.code : std::format("\"{:s}\"", a_language.setting);
		}

		// The file at a_file into a_language and a_read, or a fault saying why
		// none of it was read.
		void ReadFile(const std::string& a_name, const std::string& a_file, Language& a_language, Read& a_read)
		{
			std::error_code ec;
			std::string     bytes;
			const auto      size = std::filesystem::file_size(a_file, ec);
			if (!ec && size > MOST_BYTES) {
				a_read.faults.push_back(std::format("{:s} is bigger than 1 MB, so {:s} reads none of it.", a_name, Name()));
			} else if (ec || !ReadWhole(a_file, size, bytes)) {
				a_read.faults.push_back(std::format("{:s} could not be read, so {:s} reads none of it.", a_name, Name()));
			} else if (std::string why; const auto text = Decoded(bytes, why)) {
				ReadLines(*text, a_name, a_language, a_read);
			} else {
				a_read.faults.push_back(std::format("{:s} {:s}, so {:s} reads none of it. Save it as UTF-8.", a_name, why, Name()));
			}
		}

		// How many lines a file gave, and how many of those differ from the
		// plugin's own English.
		struct Counts
		{
			std::size_t gives = 0;
			std::size_t differ = 0;
		};

		// The lines a_read gave into a_language's lines of both tables, each
		// pointing into texts, which never grows past what it reserves.
		Counts Fill(Language& a_language, Read& a_read)
		{
			Counts counts;
			for (const auto table : TablesRead()) {
				const auto english = EnglishOf(table);
				auto&      given = a_read.given[IndexOf(table)];
				auto&      lines = a_language.lines[IndexOf(table)];
				auto&      texts = a_language.texts[IndexOf(table)];
				texts.reserve(english.size());
				for (std::size_t i = 0; i < english.size(); i++) {
					if (given[i]) {
						counts.gives++;
						counts.differ += *given[i] != english[i].text;
						lines[i] = texts.emplace_back(std::move(*given[i])).c_str();
					}
				}
			}
			return counts;
		}

		// What a file gave and every fault of it, in the main log.
		void Report(const std::string& a_name, const Language& a_language, const Read& a_read, Counts a_counts)
		{
			for (std::size_t i = 0; i < a_read.faults.size() && i < MOST_FAULTS; i++) {
				REX::WARN("{:s}", a_read.faults[i]);
			}
			if (a_read.faults.size() > MOST_FAULTS) {
				REX::WARN("{:s} has {:d} more faults, which {:s} leaves out.", a_name, a_read.faults.size() - MOST_FAULTS, Log::MainName());
			}

			std::size_t count = 0;
			for (const auto table : TablesRead()) {
				count += EnglishOf(table).size();
			}
			const auto [gives, differ] = a_counts;
			auto line = std::format("Texts: sLanguage is {:s}. {:s} gives {:d} of {:d} lines", Named(a_language), a_name, gives, count);
			if (gives < count) {
				line += std::format(", the other {:d} {:s} English", count - gives, count - gives == 1 ? "stays" : "stay");
			}
			if (a_language.code == "en" && differ > 0) {
				const auto verb = differ == 1 ? "differs" : "differ";
				line += gives < count ? std::format(", and {:d} of the {:d} {:s} from {:s}'s own English", differ, gives, verb, Name()) :
				                        std::format(", {:d} of them {:s} from {:s}'s own English", differ, verb, Name());
			}
			REX::INFO("{:s}.", line);

			// Ready to paste into a file after an update of the plugin.
			for (const auto table : TablesRead()) {
				const auto english = EnglishOf(table);
				for (std::size_t i = 0; i < english.size(); i++) {
					if (a_read.where[IndexOf(table)][i] == 0 && gives > 0) {
						REX::DEBUG("{:s} lacks {:s}={:s}", a_name, english[i].name, english[i].text);
					}
				}
			}
		}

		// The table for a_setting: the file of its code where there is one,
		// line by line over the English. Says what it found in the main log.
		const Language* Build(std::string_view a_setting)
		{
			auto* language = new Language{};
			language->setting = a_setting;
			for (const auto table : { Table::kPlugin, Table::kCore, Table::kPresets }) {
				for (const auto& line : EnglishOf(table)) {
					language->lines[IndexOf(table)].push_back(line.text);
				}
			}
			for (const auto ch : a_setting) {
				language->code += IniText::Lower(ch);
			}
			if (language->code.empty()) {
				language->code = "en";
			}
			if (language->code.size() > MOST_CODE || language->code.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") != std::string::npos) {
				REX::WARN("sLanguage \"{:s}\" is no language code (a to z and 0 to 9, up to 8), so {:s} reads no file and speaks English.", a_setting, Name());
				return language;
			}

			// The log names a file from the folder's own name on, Translations/de.ini.
			const auto folder = std::filesystem::path{ Given().textFolder }.parent_path().filename().string();
			const auto      name = std::format("{:s}/{:s}.ini", folder, language->code);
			const auto      file = std::format("{:s}{:s}.ini", Given().textFolder, language->code);
			std::error_code ec;
			if (!std::filesystem::exists(file, ec)) {
				REX::INFO("Texts: sLanguage is {:s}, and there is no {:s}, so {:s} speaks English.", Named(*language), name, Name());
				return language;
			}
			Read read;
			for (const auto table : TablesRead()) {
				read.given[IndexOf(table)].resize(EnglishOf(table).size());
				read.where[IndexOf(table)].resize(EnglishOf(table).size());
			}
			ReadFile(name, file, *language, read);
			Report(name, *language, read, Fill(*language, read));
			return language;
		}

		// Set by Load. Before it every line is English.
		std::atomic<bool> g_ready{ false };

		// The table the last Pick used, the one to try first.
		std::atomic<const Language*> g_last{ nullptr };

		// Every table built, kept for a change back to an earlier sLanguage.
		// The lock lets 1 thread at a time look up or build one.
		std::mutex                   g_lock;
		std::vector<const Language*> g_tables;

		// The table of sLanguage as it reads now, built the first time it is
		// asked for. Nothing before Load.
		const Language* TableNow()
		{
			if (!g_ready.load(std::memory_order_acquire)) {
				return nullptr;
			}
			// Read from Fallout 4's setting at every call, so the page
			// follows a change from the console. Read by ID, so a call does
			// not search every INI setting by name. Copied, since a setini
			// from the console frees the engine's string while this may
			// still wait on the lock.
			static const REL::Relocation<RE::Setting*> setting{ RE::ID::Setting::sLanguage };
			const std::string                          value{ setting.get()->GetString() };
			if (const auto* last = g_last.load(std::memory_order_acquire); last && last->setting == value) {
				return last;
			}
			std::scoped_lock lock{ g_lock };
			const auto       it = std::ranges::find_if(g_tables, [&](const Language* a_language) { return a_language->setting == value; });
			const auto*      table = it != g_tables.end() ? *it : g_tables.emplace_back(Build(value));
			g_last.store(table, std::memory_order_release);
			return table;
		}
	}

	void Load()
	{
		g_ready.store(true, std::memory_order_release);
		static_cast<void>(TableNow());
	}

	std::optional<Key> KeyOf(std::string_view a_name, Table a_table)
	{
		const auto english = EnglishOf(a_table);
		for (std::size_t i = 0; i < english.size(); i++) {
			if (SameName(english[i].name, a_name)) {
				return Key{ static_cast<std::uint16_t>(i), a_table };
			}
		}
		return std::nullopt;
	}

	const char* Pick(Key a_key)
	{
		const auto* table = TableNow();
		return table ? table->lines[IndexOf(a_key.table)][a_key.index] : InEnglish(a_key);
	}

	// Build points a line the file lacks at the English text itself, so the
	// same address means the file has no such line. With no file read, every
	// table's texts are empty and every line is English, so it counts as
	// English.
	bool Translated(Key a_key)
	{
		const auto* table = TableNow();
		return !table || table->code == "en" || std::ranges::all_of(table->texts, [](const auto& a_texts) { return a_texts.empty(); }) ||
		       table->lines[IndexOf(a_key.table)][a_key.index] != InEnglish(a_key);
	}

	const char* InEnglish(Key a_key)
	{
		return EnglishOf(a_key.table)[a_key.index].text;
	}

	Layout LayoutNow()
	{
		const auto* table = TableNow();
		return table ? Layout{ table->code, table->lineWidth, table->rowLines } : Layout{ "en" };
	}
}
