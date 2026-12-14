#!/usr/bin/env python
# Build script for the Unity-style 2D particle system GDExtension.
#
# Usage (from this "extension" folder):
#   scons                                  -> Windows debug build (editor + debug exports)
#   scons target=template_release          -> Windows release build (release exports)
#   scons platform=linux / android / web   -> other platforms (see README.md)

import os

# Target the Godot 4.8 API using the bindings bundled in godot-cpp.
env = SConscript("godot-cpp/SConstruct", {"api_version": "4.8"})

env.Append(CPPPATH=["src/"])
sources = Glob("src/*.cpp")

# Compiled libraries go straight into the Godot project's addon folder.
# Override with out=<folder>/ (the GitHub build uses out=bin/).
addon_bin = ARGUMENTS.get("out", "../particle-system-unity/addons/custom_particles/bin/")
lib_name = "libcustom_particles"

if env["platform"] == "macos":
    library = env.SharedLibrary(
        addon_bin + "{0}.macos.{1}.framework/{0}.macos.{1}".format(lib_name, env["target"]),
        source=sources,
    )
elif env["platform"] == "ios":
    library = env.StaticLibrary(
        addon_bin + "{}.ios.{}.a".format(lib_name, env["target"]),
        source=sources,
    )
else:
    library = env.SharedLibrary(
        addon_bin + "{}{}{}".format(lib_name, env["suffix"], env["SHLIBSUFFIX"]),
        source=sources,
    )

env.NoCache(library)
Default(library)
