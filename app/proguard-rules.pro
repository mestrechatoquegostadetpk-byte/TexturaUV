# Mantém os métodos nativos (JNI) mesmo se você ligar o R8 (isMinifyEnabled = true).
-keepclasseswithmembernames class * {
    native <methods>;
}
