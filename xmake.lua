-- include subprojects
includes("extern/commonlibf4")

-- name and version
local plugin_name = "QuitRattling"
local plugin_version = "0.1.0"

-- set project constants
set_project(plugin_name)
set_version(plugin_version)
set_license("GPL-3.0")
set_languages("c++23")
set_warnings("allextra")
set_encodings("utf-8")

-- add common rules
add_rules("mode.releasedbg", "mode.debug")
set_defaultmode("releasedbg")

-- one set of IDs per runtime family: OG, NG, AE
add_defines("COMMONLIB_RUNTIMECOUNT=3")

-- define targets
target(plugin_name)
    add_rules("commonlibf4.plugin", {
        name = plugin_name,
        author = "zzzynxbutbetter",
        description = "Gear, foliage and impact sounds for Fallout 4"
    })

    -- add src files
    add_files("src/**.cpp")
    add_headerfiles("src/**.h")
    add_includedirs("src", "extern/F4SEMenuFramework")
    add_defines("_SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING")  -- from the menu SDK header
    set_pcxxheader("src/pch.h")
