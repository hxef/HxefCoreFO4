#include "hxef/CoSave.h"

#include <string>
#include <unordered_set>

namespace hxef::CoSave
{
	namespace
	{
		// The plugin's table, set once at plugin load before any game thread
		// runs, then only read by the 3 callbacks.
		std::vector<Record> g_records;
		bool                g_registered = false;

		// A type's 4 letters for a log line, as the plugin writes them ('ADRN').
		std::string Letters(std::uint32_t a_type)
		{
			std::string letters;
			for (int shift = 24; shift >= 0; shift -= 8) {
				const auto letter = static_cast<char>((a_type >> shift) & 0xFF);
				letters += letter >= ' ' && letter <= '~' ? letter : '?';
			}
			return letters;
		}

		void Save(const F4SE::SerializationInterface* a_intfc)
		{
			if (!a_intfc) {
				return;
			}
			std::vector<std::byte> bytes;
			for (const auto& record : g_records) {
				if (!record.save) {
					continue;
				}
				bytes.clear();
				record.save(bytes);
				if (bytes.empty()) {
					continue;
				}
				if (bytes.size() > MOST_BYTES ||
					!a_intfc->WriteRecord(record.type, record.version, bytes.data(), static_cast<std::uint32_t>(bytes.size()))) {
					REX::WARN("The co-save record {:s} of {:d} bytes could not be written, so this save lacks it.", Letters(record.type), bytes.size());
				}
			}
		}

		// GetNextRecordInfo skips what a record left unread, so a type the
		// table does not hold is passed over.
		void Load(const F4SE::SerializationInterface* a_intfc)
		{
			std::uint32_t          type = 0;
			std::uint32_t          version = 0;
			std::uint32_t          length = 0;
			std::vector<std::byte> bytes;
			while (a_intfc && a_intfc->GetNextRecordInfo(type, version, length)) {
				const Record* found = nullptr;
				for (const auto& record : g_records) {
					if (record.type == type) {
						found = &record;
						break;
					}
				}
				if (!found || !found->load) {
					continue;
				}
				if (length > MOST_BYTES) {
					REX::WARN("The co-save record {:s} holds {:d} bytes, more than a record may, so it is passed over.", Letters(type), length);
					continue;
				}
				bytes.resize(length);
				if (length > 0 && a_intfc->ReadRecordData(bytes.data(), length) != length) {
					REX::WARN("The co-save record {:s} ends before its {:d} bytes, so it is passed over.", Letters(type), length);
					continue;
				}
				found->load(version, bytes);
			}
		}

		void Revert(const F4SE::SerializationInterface*)
		{
			for (const auto& record : g_records) {
				if (record.revert) {
					record.revert();
				}
			}
		}
	}

	bool Register(std::uint32_t a_uniqueId, std::span<const Record> a_records)
	{
		if (g_registered) {
			REX::ERROR("The co-save records were handed over before, so the second table is left out.");
			return false;
		}
		std::unordered_set<std::uint32_t> types;
		for (const auto& record : a_records) {
			if (!types.insert(record.type).second) {
				REX::ERROR("2 co-save records share the type {:s}, so no record is kept.", Letters(record.type));
				return false;
			}
		}
		const auto* serialization = F4SE::GetSerializationInterface();
		if (!serialization) {
			return false;
		}
		g_records.assign(a_records.begin(), a_records.end());
		g_registered = true;
		serialization->SetUniqueID(a_uniqueId);
		serialization->SetRevertCallback(Revert);
		serialization->SetSaveCallback(Save);
		serialization->SetLoadCallback(Load);
		return true;
	}
}
