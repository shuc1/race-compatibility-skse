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
-- direct-hooking build
target(string.lower(projectabbr) .. ".ng.direct", function()
    set_default(false)
    set_group("direct")
    add_deps("commonlibsse-ng")
    set_targetdir(path.join("$(builddir)", "$(mode)", "ng", "direct"))
    add_rules("rcs")
end)

-- detours build
target(string.lower(projectabbr) .. ".ng.detours", function()
    set_default(true)
    set_group("detours")
    add_deps("commonlibsse-ng")
    -- add detours specific rules
    add_packages("microsoft-detours")
    add_defines("DETOURS", { public = false })
    set_targetdir(path.join("$(builddir)", "$(mode)", "ng", "detours"))
    add_rules("rcs")
end)

-- AE-only direct-hooking build
target(string.lower(projectabbr) .. ".ae.direct", function()
    set_default(false)
    set_group("direct")
    add_deps("commonlibsse-ng-ae")
    set_targetdir(path.join("$(builddir)", "$(mode)", "ae", "direct"))
    add_rules("rcs")
end)
