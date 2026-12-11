-- xpack
includes("@builtin/xpack")

local plugindir = plugindir
local modetable = {
    -- main file
    release = {name=projecttitle, file_id=3210595, category="main",description=[[
Main file, supports Skyrim SE 1.5.97, AE 1.6.1170/1.6.1179(GOG), AE 1.7.99+, and VR 1.4.15.1.

The DLLs are built using GitHub Actions. Their integrity and build provenance can be verified using file hashes and GitHub Artifact Attestations.]]},

    -- pdb build
    releasedbg = {name=projecttitle .. "-PDB Build", file_id=3210601, category="miscellaneous", description=[[
Main file built in releasedbg mode with matching .pdb files included for debugging or CrashLogger.]]},
}
local packtable = {
    {id="ng.detours", suffix=""},
    {id="ae.direct", suffix="-AE"},
}

for _, pack in ipairs(packtable) do
    xpack("rcs." .. pack.id, function()
        set_formats("zip")

        on_load(function(package)
            import("core.base.option")
            import("core.project.project")
            import("core.project.config")
            package.outputdir = function()
                return option.get("outputdir") or path.join(config.builddir(), "xpack")
            end
            local mode = config.mode()
            local metadata = modetable[mode]
            local name = metadata.name .. pack.suffix

            package:set("basename", name:gsub("%s+", "-") .. "-" .. project.version())

            -- fomod metadata and installer
            package:add("installfiles", "res/(fomod/info.xml)", "res/(fomod/ModuleConfig.xml)")

            -- main files
            local directory = pack.id:gsub("%.", "/")
            local filedir = path.join(config.builddir(), mode, directory)
            package:add("installfiles", path.join(filedir, "*.dll"), {prefixdir = plugindir})
            if mode == "releasedbg" then
                package:add("installfiles", path.join(filedir, project.name() .. ".pdb"), {prefixdir = plugindir})
            end
        end)

        after_package(function(package)
            import("core.base.json")
            import("core.project.config")
            local directory = path.join(config.builddir(), "xpack", package:name())
            if os.isdir(directory) and os.emptydir(directory) then
                os.rmdir(directory)
            end

            -- summary
            local metadata = modetable[config.mode()]
            print("[package]: " .. json.encode({
                filename = package:basename() .. package:extension(),
                name = metadata.name .. pack.suffix,
                file_id = metadata.file_id,
                category = metadata.category,
                description = metadata.description,
            }))
        end)
    end)
end
