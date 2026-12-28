plugins {
    id("com.android.application")
}

val keystorePath: String? = System.getenv("ANDROID_KEYSTORE_PATH")
val keystorePassword: String? = System.getenv("ANDROID_KEYSTORE_PASSWORD")
val hasKeystore: Boolean = keystorePath != null && keystorePassword != null &&
    File(keystorePath).isFile

android {
    namespace = "com.laffeynyaa.manotete"
    compileSdk = 37

    // The module is pure Java; Gradle's Kotlin DSL runs only in the Gradle
    // process and never adds the Kotlin standard library to the APK.
    enableKotlin = false

    defaultConfig {
        applicationId = "com.laffeynyaa.manotete"
        minSdk = 21
        targetSdk = 37
        versionCode = 8
        versionName = "0.3.3"
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    signingConfigs {
        create("manotete") {
            if (hasKeystore) {
                storeFile = file(keystorePath!!)
                storePassword = keystorePassword
                keyAlias = "manotete"
                keyPassword = keystorePassword
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = true
            if (hasKeystore) {
                signingConfig = signingConfigs.getByName("manotete")
            }
        }
        debug {
            if (hasKeystore) {
                signingConfig = signingConfigs.getByName("manotete")
            }
        }
    }

    packaging {
        jniLibs {
            useLegacyPackaging = true
        }
    }

    sourceSets {
        getByName("main") {
            jniLibs.srcDir("libs")
            java.srcDir(
                project.findProperty("manoteteSdlJavaDir")
                    ?: "../../../third_party/sdl3/android/java"
            )
        }
    }

    lint {
        abortOnError = false
    }
}

dependencies {
}
