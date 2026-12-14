// Our CI only (android/ci/gradle-retry.sh passes it with --init-script): Maven Central is reached
// through Google's public mirror of it. Maven Central answers 429 (Too Many Requests) to busy
// shared runners, above all when a new AGP brings hundreds of files the Gradle cache does not
// have yet (2026-12-14: three tries over five minutes all refused). The build files keep plain
// google() and mavenCentral(), so local builds and F-Droid's own builds resolve as before; the
// mirror serves the same files and Gradle checks them as usual.
// NULL JSFX • https://nulljsfx.tech • MIT License
val mirror = uri("https://maven-central.storage-download.googleapis.com/maven2/")

fun useMirror(repos: RepositoryHandler) = repos.withType(MavenArtifactRepository::class.java).configureEach {
    if (url.host == "repo.maven.apache.org" || url.host == "repo1.maven.org") url = mirror
}

settingsEvaluated {
    useMirror(pluginManagement.repositories)
    useMirror(dependencyResolutionManagement.repositories)
}
allprojects {
    useMirror(buildscript.repositories)
    useMirror(repositories)
}
