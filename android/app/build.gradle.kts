import java.security.MessageDigest
import javax.inject.Inject
import org.gradle.api.DefaultTask
import org.gradle.api.file.DirectoryProperty
import org.gradle.api.file.FileSystemOperations
import org.gradle.api.tasks.InputDirectory
import org.gradle.api.tasks.OutputDirectory
import org.gradle.api.tasks.PathSensitive
import org.gradle.api.tasks.PathSensitivity
import org.gradle.api.tasks.TaskAction

plugins {
    alias(libs.plugins.android.application)
}

val surgeDataSourceDir = layout.projectDirectory.dir("../../resources/data")
val generatedSurgeAssetsRoot = layout.buildDirectory.dir("generated/surge-assets")

abstract class StageSurgeAssetsTask : DefaultTask() {
    @get:InputDirectory
    @get:PathSensitive(PathSensitivity.RELATIVE)
    abstract val sourceDir: DirectoryProperty

    @get:OutputDirectory
    abstract val outputDir: DirectoryProperty

    @get:Inject
    abstract val fileSystemOperations: FileSystemOperations

    @TaskAction
    fun stage() {
        val sourceRoot = sourceDir.get().asFile
        val outputRoot = outputDir.get().asFile
        val dataOutput = outputRoot.resolve("SurgeXTData")

        fileSystemOperations.delete {
            delete(outputRoot)
        }
        fileSystemOperations.copy {
            from(sourceRoot)
            into(dataOutput)
        }

        val digest = MessageDigest.getInstance("SHA-256")
        sourceRoot.walkTopDown()
            .filter { it.isFile }
            .sortedBy { it.relativeTo(sourceRoot).invariantSeparatorsPath }
            .forEach { file ->
                digest.update(file.relativeTo(sourceRoot).invariantSeparatorsPath.toByteArray(Charsets.UTF_8))
                digest.update(0)
                file.inputStream().use { input ->
                    val buffer = ByteArray(DEFAULT_BUFFER_SIZE)
                    while (true) {
                        val count = input.read(buffer)
                        if (count < 0) {
                            break
                        }
                        digest.update(buffer, 0, count)
                    }
                }
                digest.update(0)
            }

        val hash = digest.digest().joinToString("") { "%02x".format(it) }
        dataOutput.resolve("surge-xt-assets-version.txt").writeText("$hash\n")
    }
}

val stageSurgeAssets by tasks.registering(StageSurgeAssetsTask::class) {
    description = "Stages Surge factory assets for Android packaging"
    sourceDir.set(surgeDataSourceDir)
    outputDir.set(generatedSurgeAssetsRoot)
}

// Optional real release signing. Supply all four values through Gradle properties
// (surge.release.storeFile, surge.release.storePassword, surge.release.keyAlias,
// surge.release.keyPassword) or environment variables (SURGE_RELEASE_STORE_FILE,
// SURGE_RELEASE_STORE_PASSWORD, SURGE_RELEASE_KEY_ALIAS, SURGE_RELEASE_KEY_PASSWORD).
// Without a complete configuration the release build stays debug-signed for sideloading.
val releaseStoreFilePath = providers.gradleProperty("surge.release.storeFile").orNull
    ?: providers.environmentVariable("SURGE_RELEASE_STORE_FILE").orNull
val releaseStoreFile = releaseStoreFilePath
    ?.trim()
    ?.takeIf { it.isNotEmpty() }
    ?.let { path ->
        val moduleRelative = project.file(path)
        if (moduleRelative.exists()) moduleRelative else rootProject.file(path).takeIf { it.exists() }
    }
val releaseStorePassword = providers.gradleProperty("surge.release.storePassword").orNull
    ?: providers.environmentVariable("SURGE_RELEASE_STORE_PASSWORD").orNull
val releaseKeyAlias = providers.gradleProperty("surge.release.keyAlias").orNull
    ?: providers.environmentVariable("SURGE_RELEASE_KEY_ALIAS").orNull
val releaseKeyPassword = providers.gradleProperty("surge.release.keyPassword").orNull
    ?: providers.environmentVariable("SURGE_RELEASE_KEY_PASSWORD").orNull

val releaseSigningReady = releaseStoreFile != null &&
    !releaseStorePassword.isNullOrEmpty() &&
    !releaseKeyAlias.isNullOrEmpty() &&
    !releaseKeyPassword.isNullOrEmpty()

if (!releaseSigningReady &&
    listOf(releaseStoreFilePath, releaseStorePassword, releaseKeyAlias, releaseKeyPassword)
        .any { !it.isNullOrEmpty() }
) {
    logger.warn(
        "Surge XT: incomplete release signing configuration; falling back to debug signing. " +
            "Set SURGE_RELEASE_STORE_FILE, SURGE_RELEASE_STORE_PASSWORD, SURGE_RELEASE_KEY_ALIAS " +
            "and SURGE_RELEASE_KEY_PASSWORD (or the matching surge.release.* Gradle properties) " +
            "to sign the APK with a release keystore."
    )
}

android {
    namespace = "com.shahroodazerov.surgext"
    compileSdk = 36

    defaultConfig {
        applicationId = "com.shahroodazerov.surgext"
        minSdk = 29
        targetSdk = 36
        versionCode = 2
        versionName = "2.0"
        ndk {
            abiFilters += listOf("arm64-v8a")
        }
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
        externalNativeBuild {
            cmake {
                arguments(
                    "-DANDROID_PLATFORM=android-29",
                    "-DSURGE_SKIP_DISTRIBUTION=TRUE",
                    "-DCMAKE_POLICY_VERSION_MINIMUM=3.5"
                )
                abiFilters("arm64-v8a")
                targets("surge-xt_Standalone")
            }
        }
    }

    signingConfigs {
        if (releaseSigningReady) {
            create("release") {
                storeFile = requireNotNull(releaseStoreFile)
                storePassword = releaseStorePassword.orEmpty()
                keyAlias = releaseKeyAlias.orEmpty()
                keyPassword = releaseKeyPassword.orEmpty()
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            signingConfig = signingConfigs.getByName(if (releaseSigningReady) "release" else "debug")
            externalNativeBuild {
                cmake {
                    // Gradle defaults release builds to RelWithDebInfo, whose -O2 comes after
                    // (and overrides) the -O3 in the top-level CMakeLists.txt. Build as Release
                    // so the DSP is fully optimized. The Android optimization and thin-LTO
                    // flags live in the top-level CMakeLists.txt only; CMake's own LTO
                    // switch (ENABLE_LTO) would try to use the removed gold linker.
                    arguments("-DCMAKE_BUILD_TYPE=Release", "-DENABLE_LTO=OFF")
                }
            }
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }

    packaging {
        jniLibs {
            // Keep native libraries uncompressed and page-aligned in the APK. This is
            // required for 16 KB page-size devices (Android 15+) and avoids extraction
            // of the large Surge XT shared library at install time.
            useLegacyPackaging = false
        }
    }

    externalNativeBuild {
        cmake {
            path = file("../../CMakeLists.txt")
        }
    }
    ndkVersion = "28.2.13676358"
}

androidComponents {
    onVariants(selector().all()) { variant ->
        variant.sources.assets?.addGeneratedSourceDirectory(stageSurgeAssets) {
            it.outputDir
        }
    }
}

dependencies {
    testImplementation(libs.junit)
    androidTestImplementation(libs.espresso.core)
    androidTestImplementation(libs.ext.junit)
}
