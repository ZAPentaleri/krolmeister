// Part of the Krolmeister Project (2019-2026).

plugins {
    alias(libs.plugins.android.application) apply false
}

// Every project's build folder is outside the repository, in build-dirs/android/<project> at the top of the
// workspace (beside the repository folder): nothing a build makes stays inside the repository.
// (A game's own app, krolmeister-engine/tools/neo_export.py, builds in a folder of its own, -PkrolGameBuildDir, so that
// the client's build is left as it is; the EMU and NEO flavors, -PkrolFlavor, in build-dirs/android-emu and android-neo.)
val flavorFolder = (project.findProperty("krolFlavor") as String?)?.uppercase()?.takeIf { it == "EMU" || it == "NEO" }
    ?.let { "android-" + it.lowercase() } ?: "android"
val outsideBuilds = (project.findProperty("krolGameBuildDir") as String?)?.let { File(it) }
    ?: rootDir.resolve("../../../../build-dirs/$flavorFolder").normalize()
allprojects {
    layout.buildDirectory.set(outsideBuilds.resolve(name))
}
