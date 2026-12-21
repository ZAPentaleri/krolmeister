# Part of the Krolmeister Project (2019-2026).
# The release build's shrinking: what the native library reaches by name is kept as it is named.

# The native bridge: every external function is found by its class's and its own name (Java_net_zoetrophy_...), and the
# native code finds NativeEngine itself and calls its openLink by name.
-keep class net.zoetrophy.krolmeister.NativeEngine { *; }
-keepclasseswithmembernames,includedescriptorclasses class * {
    native <methods>;
}
