// Part of the Krolmeister Project (2019-2026).

import java.util.Properties

plugins {
    alias(libs.plugins.android.application)
}

// The app's version, X.Y.Z, is kept in version.properties at the top of the project, shared by every
// platform (DD-018). Z goes up by one
// each time the app itself is built (any "assemble" task); builds of the native code alone, which the
// tests use, leave it as it is. X and Y are changed by hand in that file.
val versionFile = rootProject.file("../../version.properties")
val appVersion = Properties().apply { versionFile.inputStream().use { load(it) } }
// (Built through tools/build_clients.py, which raises the one version shared by every client itself and then
// builds each client it names, the app is told so and leaves the number as it finds it: DD-018.)
val versionKept = project.hasProperty("krolKeepVersion")
if (!versionKept && gradle.startParameter.taskNames.any { it.substringAfterLast(':').startsWith("assemble") }) {
    appVersion["patch"] = ((appVersion["patch"] as String).toInt() + 1).toString()
    versionFile.writeText(
        "# The app's version (DD-018). patch goes up by itself with each build of the app.\n" +
            listOf("major", "minor", "patch").joinToString("") { "$it=${appVersion[it]}\n" }
    )
}
val versionMajor = (appVersion["major"] as String).toInt()
val versionMinor = (appVersion["minor"] as String).toInt()
val versionPatch = (appVersion["patch"] as String).toInt()
val appVersionName = "$versionMajor.$versionMinor.$versionPatch"

// The release build's signing, from a properties file kept outside the repository (storeFile, storePassword, keyAlias,
// keyPassword): its path is the environment's KROL_SIGNING_PROPS, or else the Gradle property krolSigningProps (for
// example in the Gradle user home's gradle.properties). Without one a release build is refused, never left unsigned.
// A game's own app (krolmeister-engine/tools/neo_export.py, -PkrolGame=PACKAGE): the game alone, opening straight into
// it, under its own application id, name, icon and version. It is signed with the developer's own key, named by
// -PkrolGameSigning (a properties file as below), or else with the debug key; never with Krolmeister's own.
val gameExport = (project.findProperty("krolGame") as String?)?.takeIf { it.isNotBlank() }?.let { File(it) }
val gameSigningPath = (project.findProperty("krolGameSigning") as String?)?.takeIf { it.isNotBlank() }
val signingPropsPath = if (gameExport != null) gameSigningPath else System.getenv("KROL_SIGNING_PROPS")?.takeIf { it.isNotBlank() }
    ?: (project.findProperty("krolSigningProps") as String?)?.takeIf { it.isNotBlank() }
val signingProps = signingPropsPath?.let { path ->
    val file = File(path)
    if (!file.isFile) throw GradleException("The signing properties file named by KROL_SIGNING_PROPS or krolSigningProps is not there.")
    Properties().apply { file.inputStream().use { load(it) } }
}
if (gameExport != null && signingProps != null) {
    // (Krolmeister's own key is never used for a game's own app: the file named must name another keystore.)
    val own = (System.getenv("KROL_SIGNING_PROPS")?.takeIf { it.isNotBlank() } ?: (project.findProperty("krolSigningProps") as String?))
        ?.let { File(it) }?.takeIf { it.isFile }?.let { f -> Properties().apply { f.inputStream().use { load(it) } }.getProperty("storeFile") }
    val named = signingProps.getProperty("storeFile")
    if (own != null && named != null && File(own).canonicalFile == File(named).canonicalFile) {
        throw GradleException("A game's own app is signed with its developer's own keystore, never Krolmeister's: name another signing file.")
    }
}
val releaseAsked = gradle.startParameter.taskNames.any { it.substringAfterLast(':').let { t -> t.startsWith("assemble") && t.contains("Release") || t.startsWith("bundle") } }
if (gameExport == null && releaseAsked && signingProps == null) {
    throw GradleException("A release build is signed: set KROL_SIGNING_PROPS (or the Gradle property krolSigningProps) to the signing properties file.")
}

// The flavor (DD-049): MONO, the emulation engines and NEO together, unless -PkrolFlavor says EMU (the emulation engines
// alone) or NEO (NEO alone). A game's own app is NEO unless told otherwise. The EMU and NEO apps have application ids of
// their own (net.zoetrophy.krolmeister.emu, .neo), so all three install side by side, and are named
// Krolmeister-X.Y.Z-android-emu.apk and -android-neo.apk in builds/android-emu and builds/android-neo. In the NEO flavor
// the native library has no emulation engine, the app's code for the original games (the modern view, the package
// browser, the automatic player) is never reached and is left out of the shrunk release build, and the package browser
// is left out of the app's manifest (src/neo-flavor/AndroidManifest.xml).
val flavor = ((project.findProperty("krolFlavor") as String?)?.takeIf { it.isNotBlank() } ?: if (gameExport != null) "NEO" else "MONO").uppercase()
if (flavor !in listOf("MONO", "EMU", "NEO")) throw GradleException("-PkrolFlavor is MONO, EMU or NEO, not $flavor.")
val flavorEmulation = flavor != "NEO"
val flavorNeo = flavor != "EMU"
val flavorSuffix = if (flavor == "MONO") "" else "-" + flavor.lowercase()

android {
    namespace = "net.zoetrophy.krolmeister"
    compileSdk = 37
    ndkVersion = "30.0.16248370"

    buildFeatures {
        buildConfig = true
    }

    defaultConfig {
        applicationId = "net.zoetrophy.krolmeister"
        if (flavor != "MONO") applicationId = "net.zoetrophy.krolmeister." + flavor.lowercase()
        // (What the app's own code asks of its flavor: BuildConfig.KROL_EMULATION, BuildConfig.KROL_NEO.)
        buildConfigField("boolean", "KROL_EMULATION", flavorEmulation.toString())
        buildConfigField("boolean", "KROL_NEO", flavorNeo.toString())
        // DD-005: minimum Android version is 9 (API 28).
        minSdk = 28
        targetSdk = 37
        versionCode = versionMajor * 1_000_000 + versionMinor * 1_000 + versionPatch
        versionName = appVersionName
        if (gameExport != null) {
            applicationId = project.property("krolGameId") as String
            versionCode = (project.property("krolGameVersionCode") as String).toInt()
            versionName = project.property("krolGameVersion") as String
        }

        ndk {
            // DD-005: 64-bit ARM only for now. x86_64 is for the Android emulator: only in a build made for
            // tests (-PkrolTestTools=true or -PkrolEmulator=true), not in the builds that are handed out.
            abiFilters += "arm64-v8a"
            if (project.findProperty("krolTestTools") == "true" || project.findProperty("krolEmulator") == "true") abiFilters += "x86_64"
        }
        externalNativeBuild {
            cmake {
                cppFlags += "-std=c++20"
                // (The test tools, in the app and as programs of their own, only for a build made for tests:
                // -PkrolTestTools=true.)
                val testTools = project.findProperty("krolTestTools") == "true"
                targets += "krolmeister"
                if (testTools && flavorEmulation) targets += listOf("krolassets", "kroltouch", "krolreplies", "krolrun", "krollua")
                arguments += "-DKROL_TEST_TOOLS=" + (if (testTools) "ON" else "OFF")
                // (The core's flavor switches, both on unless the flavor leaves one out.)
                if (flavor != "MONO") {
                    arguments += "-DKROL_EMULATION=" + (if (flavorEmulation) "ON" else "OFF")
                    arguments += "-DKROL_NEO=" + (if (flavorNeo) "ON" else "OFF")
                }
                // (At most this many compiles at once, -PkrolJobs=N, as neo_export.py asks on a shared machine.)
                (project.findProperty("krolJobs") as String?)?.toIntOrNull()?.let { jobs ->
                    arguments += listOf("-DCMAKE_JOB_POOLS=krol=$jobs", "-DCMAKE_JOB_POOL_COMPILE=krol", "-DCMAKE_JOB_POOL_LINK=krol")
                }
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "4.1.2"
            // (CMake's folders outside the repository too: build-dirs/android/cxx at the top of the workspace.)
            buildStagingDirectory = (project.findProperty("krolGameBuildDir") as String?)?.let { File(it, "cxx") }
                ?: rootDir.resolve("../../../../build-dirs/android/cxx").normalize()
        }
    }

    // The open typefaces that stand in for the Windows ones the Lua games name, with their licenses.
    sourceSets["main"].assets.srcDir("../../../../krolmeister-engine/core/third_party/fonts")
    // (A game's own app: its package among the assets as neo-game.krolpkg, and its name and icon over the app's own,
    // from the folder neo_export.py made: res/ and assets/.)
    (project.findProperty("krolGameFiles") as String?)?.takeIf { gameExport != null }?.let { made ->
        for (kind in listOf("debug", "release")) {
            sourceSets[kind].res.srcDir(File(made, "res"))
            sourceSets[kind].assets.srcDir(File(made, "assets"))
        }
    }
    // (The NEO flavor: the package browser, which reads the original games' files, left out of the manifest.)
    if (!flavorEmulation) {
        for (kind in listOf("debug", "release")) sourceSets[kind].manifest.srcFile("src/neo-flavor/AndroidManifest.xml")
    }

    signingConfigs {
        if (signingProps != null) {
            create("release") {
                storeFile = File(signingProps.getProperty("storeFile"))
                storePassword = signingProps.getProperty("storePassword")
                keyAlias = signingProps.getProperty("keyAlias")
                keyPassword = signingProps.getProperty("keyPassword")
            }
        }
    }

    buildTypes {
        release {
            // (Shrunk and its names shortened, with the native bridge's classes and methods kept as the native code
            // names them: proguard-rules.pro.)
            isMinifyEnabled = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
            if (signingProps != null) signingConfig = signingConfigs.getByName("release")
            else if (gameExport != null) signingConfig = signingConfigs.getByName("debug")
        }
        debug {
            // The engine is compiled for speed in the test build too (it still carries what a
            // debugger needs): unoptimized, it runs several times slower than on a player's device.
            externalNativeBuild {
                cmake {
                    cppFlags += "-O2"
                    cFlags += "-O2"
                }
            }
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

// Each build of the app is also put in builds/android/, at the top of the workspace, under its name and
// version and its platform, as every client's build is named: Krolmeister-X.Y.Z-android.apk, or
// Krolmeister-X.Y.Z-android-debug.apk for a test build. (-PkrolBuildsInto=FOLDER puts it in that folder instead, for a
// trial build.)
val namedInto = (project.findProperty("krolBuildsInto") as String?)?.let { File(it) }
    ?: rootProject.layout.projectDirectory.dir("../../../../builds/android$flavorSuffix").asFile
listOf("Debug", "Release").forEach { kind ->
    val named = tasks.register<Copy>("name${kind}Apk") {
        from(layout.buildDirectory.dir("outputs/apk/${kind.lowercase()}")) { include("*.apk") }
        into(namedInto)
        rename {
            if (gameExport != null) "${project.property("krolGameFile")}-${project.property("krolGameVersion")}-android${if (kind == "Release") "" else "-debug"}.apk"
            else "Krolmeister-$appVersionName-android$flavorSuffix${if (kind == "Release") "" else "-debug"}.apk"
        }
    }
    tasks.matching { it.name == "assemble$kind" }.configureEach { finalizedBy(named) }
}
