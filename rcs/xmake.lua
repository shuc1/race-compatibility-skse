-- add requires
add_requires("glaze")
add_requires("microsoft-detours")

-- set compile options
set_toolchains("msvc")
set_languages("cxxlatest")
set_warnings("allextra", "error")
set_encodings("utf-8")

local currentdir = os.scriptdir()
-- generate Version.h
set_configvar("PROJECT_NAME", projectname)
set_configvar("PROJECT_TITLE", projecttitle)
set_configvar("CONFIG_KEY", projectabbr)
set_configvar("CONFIG_DIR", path.join("data", plugindir, string.lower(projectabbr)))
add_configfiles("(include/Version.h.in)", {prefixdir = path.basename(currentdir)})

-- add build configs
rule("rcs", function()
    on_load(function(target)
        import("core.project.project")

        target:set("default", true)
        target:set("arch", "x64")
        target:set("kind", "shared")
        target:set("basename", project.name()) -- dll name
        
        target:add("packages", "glaze", { public = false })

        target:add("files", path.join(currentdir, "src/*.cpp"))
        target:add("includedirs", path.join(currentdir, "include/"), { public = false })
        -- for vs studio project
        target:add("headerfiles", path.join(currentdir, "include/*.h"), { public = false })
        target:set("pcxxheader", path.join(currentdir, "include/PCH.h"), { public = false })

        target:add("cxxflags",
            "cl::/Zc:inline"
        )
    end)
end)

-- dll
-- default build
target(string.lower(projectabbr) .. ".ng", function()
    set_group("default")
    add_deps("commonlibsse-ng")
    set_targetdir(path.join("$(builddir)", "$(mode)", "default"))
    add_rules("rcs")
end)

-- detour build
target(string.lower(projectabbr) .. ".ng.detours", function()
    set_group("detours")
    add_deps("commonlibsse-ng")
    -- add detours specific rules
    add_packages("microsoft-detours")
    add_defines("DETOURS", { public = false })
    set_targetdir(path.join("$(builddir)", "$(mode)", "detours"))
    add_rules("rcs")
end)
