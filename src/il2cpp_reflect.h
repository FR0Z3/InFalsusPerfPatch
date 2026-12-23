#pragma once

#include "audio_leak_fix.h"
#include "rt_leak_fix.h"

#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <string_view>

struct Il2CppDomain;
struct Il2CppAssembly;
struct Il2CppImage;
struct Il2CppClass;
struct MethodInfo;
struct FieldInfo;
struct Il2CppType;
struct Il2CppArray;
struct Il2CppString;

struct RingBufferFields {
    int32_t offArray = -1;
    int32_t offIntA = -1;
    int32_t offIntB = -1;
    int32_t offWriteIndex = -1;
    int32_t offReadIndex = -1;

    bool HasArrayAndTwoInts() const {
        return offArray >= 0 && offIntA >= 0 && offIntB >= 0 && offIntA != offIntB;
    }
    bool HasConfirmedCursors() const {
        return offArray >= 0 && offWriteIndex >= 0 && offReadIndex >= 0 && offWriteIndex != offReadIndex;
    }
};

class Il2CppReflect {
public:
    bool Init(HMODULE gameAssembly);
    bool IsReady() const;
    bool IsRuntimeInitialized() const;

    // Attach/detach native worker thread to IL2CPP runtime before/after reflection
    void* AttachCurrentThread() const;
    void DetachThread(void* thread) const;

    // Runtime ABI queries (zero hardcoded header/array offsets)
    int32_t GetObjectHeaderSize() const;
    int32_t GetArrayHeaderSize() const;
    uint32_t GetArrayLength(const Il2CppArray* arr) const;
    int32_t GetArrayElementSize(Il2CppClass* elemClass) const;

    bool CanReadStrings() const { return string_chars_ && string_length_; }
    bool CanCreateStrings() const { return string_new_ != nullptr; }
    std::u16string_view ReadString(const Il2CppString* str) const;
    Il2CppString* CreateString(const char* utf8) const;

    const Il2CppImage* GetCorlib() const;
    const Il2CppImage* FindImage(const char* imageName) const;
    Il2CppClass* FindClass(const Il2CppImage* image, const char* ns, const char* className) const;

    const MethodInfo* FindMethodInfo(const Il2CppImage* image,
                                     const char* ns,
                                     const char* className,
                                     const char* methodName,
                                     int paramCount) const;
    void* GetValidatedMethodPointer(const MethodInfo* mi, const char* label) const;

    void* ResolveMethodPointer(const Il2CppImage* image,
                               const char* ns,
                               const char* className,
                               const char* methodName,
                               int paramCount) const;

    void* ResolveMethodByFirstParamType(const Il2CppImage* image,
                                        const char* ns,
                                        const char* className,
                                        const char* methodName,
                                        int paramCount,
                                        const char* firstParamTypeName) const;

    void* ResolveMethodByParamTypeSubstring(const Il2CppImage* image,
                                            const char* ns,
                                            const char* className,
                                            const char* methodName,
                                            int paramCount,
                                            uint32_t paramIndex,
                                            const char* typeNameSubstring) const;

    // Obfuscation-proof structural method lookup: matches a unique method on `klass`
    // solely by exact parameter count and per-parameter type-name substrings.
    void* ResolveUniqueMethodByParamTypeSubstrings(Il2CppClass* klass,
                                                   int paramCount,
                                                   const char* const* typeSubstrings,
                                                   const char* label) const;

    FieldInfo* FindField(Il2CppClass* klass, const char* fieldName) const;
    int32_t GetFieldOffset(FieldInfo* field) const;
    int32_t ResolveFieldOffset(Il2CppClass* klass, const char* fieldName) const;
    int32_t FindInstanceFieldOffsetByClass(Il2CppClass* ownerClass, Il2CppClass* targetFieldClass) const;
    bool FindInstanceFieldWithMethod(Il2CppClass* ownerClass,
                                     const char* methodName,
                                     int paramCount,
                                     int32_t& outOffset,
                                     void*& outMethodPtr,
                                     const char* label) const;
    int CollectInstanceFloatFieldOffsets(Il2CppClass* klass, int32_t* outOffsets, int maxCount) const;
    Il2CppClass* GetFieldClass(FieldInfo* field) const;
    Il2CppClass* GetMethodReturnClass(const MethodInfo* mi) const;

    bool ResolveEnumInt32(Il2CppClass* enumClass, const char* literalName, int32_t& outValue) const;
    bool InspectRingBufferFields(Il2CppClass* rbClass, Il2CppClass* elemClass, RingBufferFields& out) const;
    bool InspectGameSceneAudioTracker(Il2CppClass* gameSceneClass,
                                      Il2CppClass* threadClass,
                                      Il2CppClass* mreClass,
                                      mousefix::AudioClockTrackerLayout& out) const;
    bool CollectInstanceFieldOffsetsByClass(Il2CppClass* ownerClass,
                                            Il2CppClass* targetFieldClass,
                                            mousefix::RenderTextureFieldList& out) const;

    uintptr_t ModuleBase() const { return module_base_; }
    size_t ModuleSize() const { return module_size_; }

private:
    bool ValidateMethodPtr(void* fnPtr, const char* label) const;

    using FnDomainGet = Il2CppDomain* (*)();
    using FnGetCorlib = const Il2CppImage* (*)();
    using FnThreadGetMain = void* (*)();
    using FnThreadCurrent = void* (*)();
    using FnThreadAttach = void* (*)(Il2CppDomain*);
    using FnThreadDetach = void (*)(void*);
    using FnDomainGetAssemblies = const Il2CppAssembly** (*)(const Il2CppDomain*, size_t*);
    using FnAssemblyGetImage = const Il2CppImage* (*)(const Il2CppAssembly*);
    using FnImageGetName = const char* (*)(const Il2CppImage*);
    using FnClassFromName = Il2CppClass* (*)(const Il2CppImage*, const char*, const char*);
    using FnClassGetMethodFromName = const MethodInfo* (*)(Il2CppClass*, const char*, int);
    using FnClassGetMethods = const MethodInfo* (*)(Il2CppClass*, void**);
    using FnMethodGetName = const char* (*)(const MethodInfo*);
    using FnMethodGetParamCount = uint32_t (*)(const MethodInfo*);
    using FnMethodGetParam = const Il2CppType* (*)(const MethodInfo*, uint32_t);
    using FnMethodGetReturnType = const Il2CppType* (*)(const MethodInfo*);
    using FnTypeGetName = char* (*)(const Il2CppType*);
    using FnTypeGetType = int (*)(const Il2CppType*);
    using FnTypeGetClassOrElem = Il2CppClass* (*)(const Il2CppType*);
    using FnClassFromType = Il2CppClass* (*)(const Il2CppType*);
    using FnFree = void (*)(void*);
    using FnClassGetFieldFromName = FieldInfo* (*)(Il2CppClass*, const char*);
    using FnClassGetFields = FieldInfo* (*)(Il2CppClass*, void**);
    using FnFieldGetName = const char* (*)(FieldInfo*);
    using FnFieldGetType = const Il2CppType* (*)(FieldInfo*);
    using FnFieldGetFlags = int (*)(FieldInfo*);
    using FnFieldGetOffset = size_t (*)(FieldInfo*);
    using FnFieldStaticGetValue = void (*)(FieldInfo*, void*);
    using FnClassValueSize = int32_t (*)(Il2CppClass*, uint32_t*);
    using FnClassArrayElemSize = int32_t (*)(const Il2CppClass*);
    using FnObjectHeaderSize = uint32_t (*)();
    using FnArrayHeaderSize = uint32_t (*)();
    using FnArrayLength = uint32_t (*)(const Il2CppArray*);

    FnDomainGet domain_get_ = nullptr;
    FnGetCorlib get_corlib_ = nullptr;
    FnThreadGetMain thread_get_main_ = nullptr;
    FnThreadCurrent thread_current_ = nullptr;
    FnThreadAttach thread_attach_ = nullptr;
    FnThreadDetach thread_detach_ = nullptr;
    FnDomainGetAssemblies domain_get_assemblies_ = nullptr;
    FnAssemblyGetImage assembly_get_image_ = nullptr;
    FnImageGetName image_get_name_ = nullptr;
    FnClassFromName class_from_name_ = nullptr;
    FnClassGetMethodFromName class_get_method_from_name_ = nullptr;
    FnClassGetMethods class_get_methods_ = nullptr;
    FnMethodGetName method_get_name_ = nullptr;
    FnMethodGetParamCount method_get_param_count_ = nullptr;
    FnMethodGetParam method_get_param_ = nullptr;
    FnMethodGetReturnType method_get_return_type_ = nullptr;
    FnTypeGetName type_get_name_ = nullptr;
    FnTypeGetType type_get_type_ = nullptr;
    FnTypeGetClassOrElem type_get_class_or_elem_ = nullptr;
    FnClassFromType class_from_type_ = nullptr;
    FnFree il2cpp_free_ = nullptr;
    FnClassGetFieldFromName class_get_field_from_name_ = nullptr;
    FnClassGetFields class_get_fields_ = nullptr;
    FnFieldGetName field_get_name_ = nullptr;
    FnFieldGetType field_get_type_ = nullptr;
    FnFieldGetFlags field_get_flags_ = nullptr;
    FnFieldGetOffset field_get_offset_ = nullptr;
    FnFieldStaticGetValue field_static_get_value_ = nullptr;
    FnClassValueSize class_value_size_ = nullptr;
    FnClassArrayElemSize class_array_elem_size_ = nullptr;
    FnObjectHeaderSize object_header_size_ = nullptr;
    FnArrayHeaderSize array_header_size_ = nullptr;
    FnArrayLength array_length_ = nullptr;
    const char16_t* (*string_chars_)(const Il2CppString*) = nullptr;
    int32_t (*string_length_)(const Il2CppString*) = nullptr;
    Il2CppString* (*string_new_)(const char*) = nullptr;

    uintptr_t module_base_ = 0;
    size_t module_size_ = 0;
};
