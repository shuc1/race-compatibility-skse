-- xpack
includes("@builtin/xpack")
-- fomod vars

local packtable = {
    -- main file
    {mode="release", name=projecttitle, file_id=3210595, category="main",description=[[
Main file, supports Skyrim SE 1.5.97, AE 1.6.1170/1.6.1179(GOG), AE 1.7.99+, and VR 1.4.15.1.

The DLLs are built using GitHub Actions. Their integrity and build provenance can be verified using file hashes and GitHub Artifact Attestations.]]},

    -- pdb build
    {mode="releasedbg", name=projecttitle .. "-PDB Build", file_id=3210601, category="miscellaneous", description=[[
Main file built in releasedbg mode with matching .pdb files included for debugging or CrashLogger.]]},
}

for _, pack in ipairs(packtable) do
    xpack(pack.mode, function()
        set_formats("zip")

        on_load(function(package)
            import("core.project.project")
            import("core.project.config")
            
            package:set("basename", pack.name:gsub("%s+", "-") .. "-" .. project.version())

            -- res files
            package:add("installfiles", "res/(**)|**.in|**.lua|schema/**")
            -- main files
            local filedir = path.join(config.builddir(), pack.mode)
            for _, folder in ipairs({"default", "detours"}) do
                package:add("installfiles", path.join(filedir, "(" .. folder .. "/" .. project.name() .. ".dll)"))
                if pack.mode == "releasedbg" then
                    package:add("installfiles", path.join(filedir, "(" .. folder .. "/" .. project.name() .. ".pdb)"))
                end
            end
        end)

        after_package(function(package)
            -- move the zip file to xpack/
            local outdir = path.normalize(path.directory(package:outputfile()))
            local pattern = path.normalize(pack.mode):gsub("(%W)", "%%%1") .. "$"
            local packdir = outdir:gsub(pattern, "")
            os.mv(package:outputfile(), packdir)
            os.rmdir(path.join(packdir, path.split(pack.mode)[1]))

            -- summary
            import("core.base.json")
            print("[package]: " .. json.encode({
                filename = package:basename() .. package:extension(),
                name = pack.name,
                file_id = pack.file_id,
                category = pack.category,
                description = pack.description,
            }))
        end)
    end)
end
