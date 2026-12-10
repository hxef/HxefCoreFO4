-- The version names a plugin fills its files with, such as a Papyrus script's
-- .psc.in, so every file it fills names the same version.

-- ${<a_prefix>_VERSION} and ${<a_prefix>_VERSION_NUMBER} for a_version, such
-- as "1.9.1": the text as given, and major times 10000 plus minor times 100
-- plus patch, 10901 for 1.9.1. A minor or a patch past 99 would not fit that
-- number, so it stops. Code that works the number out in the game must give
-- the same number.
function configvars(a_version, a_prefix)
    local major, minor, patch = (a_version or ""):match("^(%d+)%.(%d+)%.(%d+)$")
    if not major or tonumber(minor) > 99 or tonumber(patch) > 99 then
        raise("the version \"%s\" is not major.minor.patch with a minor and a patch up to 99", a_version or "")
    end
    return {
        [a_prefix .. "_VERSION"] = a_version,
        [a_prefix .. "_VERSION_NUMBER"] = tonumber(major) * 10000 + tonumber(minor) * 100 + tonumber(patch),
    }
end
