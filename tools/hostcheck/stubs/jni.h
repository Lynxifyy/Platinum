#pragma once
#include <cstdint>
typedef int8_t jboolean; typedef int8_t jbyte; typedef uint16_t jchar; typedef int16_t jshort;
typedef int32_t jint; typedef int64_t jlong; typedef float jfloat; typedef double jdouble;
typedef int32_t jsize;
typedef void* jobject; typedef void* jclass; typedef void* jstring; typedef void* jarray;
typedef void* jlongArray; typedef void* jmethodID; typedef void* jfieldID;
struct _JavaVM; typedef _JavaVM* JavaVM;
#define JNI_TRUE 1
#define JNI_FALSE 0
struct JNIEnv {
  jclass FindClass(const char*);
  jobject NewGlobalRef(jobject);
  void DeleteGlobalRef(jobject);
  void DeleteLocalRef(jobject);
  jmethodID GetMethodID(jclass, const char*, const char*);
  jmethodID GetStaticMethodID(jclass, const char*, const char*);
  jint CallIntMethod(jobject, jmethodID, ...);
  jfloat CallFloatMethod(jobject, jmethodID, ...);
  jlong CallLongMethod(jobject, jmethodID, ...);
  jobject CallObjectMethod(jobject, jmethodID, ...);
  jobject CallStaticObjectMethod(jclass, jmethodID, ...);
  jboolean CallBooleanMethod(jobject, jmethodID, ...);
  void CallVoidMethod(jobject, jmethodID, ...);
  jsize GetArrayLength(jarray);
  void GetLongArrayRegion(jlongArray, jsize, jsize, jlong*);
  void SetLongArrayRegion(jlongArray, jsize, jsize, const jlong*);
  jlongArray NewLongArray(jsize);
  jboolean ExceptionCheck();
  void ExceptionClear();
  jclass GetObjectClass(jobject);
  jstring NewStringUTF(const char*);
};
