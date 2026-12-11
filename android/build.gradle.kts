// AGP 9 builds Kotlin itself (built-in Kotlin): no org.jetbrains.kotlin.android plugin. The
// Kotlin Gradle plugin is pinned here, above AGP's own runtime dependency (2.2.10 for AGP 9.5),
// as developer.android.com/build/migrate-to-built-in-kotlin describes.
buildscript {
    dependencies {
        classpath("org.jetbrains.kotlin:kotlin-gradle-plugin:2.4.21")
    }
}
plugins {
    id("com.android.application") version "9.5.3" apply false
}
