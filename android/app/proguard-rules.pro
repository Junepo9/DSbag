# DSbag: keep JNI entry points
-keepclasseswithmembernames class * {
    native <methods>;
}
-keep class com.dsbag.app.MainActivity { *; }
