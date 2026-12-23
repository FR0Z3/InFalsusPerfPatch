#include "il2cpp_reflect.h"
#include "config.h"

#include <cctype>
#include <cstdio>
#include <cstring>

namespace {

// Standard ECMA-335 metadata constants
constexpr int kIl2CppTypeBoolean = 0x02;
constexpr int kIl2CppTypeI4 = 0x08;
constexpr int kIl2CppTypeR4 = 0x0C;
constexpr int kIl2CppTypeClass = 0x12;
constexpr int kIl2CppTypeSzArray = 0x1D;
constexpr int kFieldAttrStatic = 0x0010;
constexpr int kFieldAttrLiteral = 0x0040;

bool ImageNameMatches(const char* actual, const char* expected) {
    if (!actual || !expected) return false;
    if (_stricmp(actual, expected) == 0) return true;

    size_t alen = std::strlen(actual);
    size_t elen = std::strlen(expected);
    if (elen > 4 && _stricmp(expected + elen - 4, ".dll") == 0) {
        if (alen == elen - 4 && _strnicmp(actual, expected, alen) == 0) return true;
    }
    if (alen > 4 && _stricmp(actual + alen - 4, ".dll") == 0) {
        if (elen == alen - 4 && _strnicmp(actual, expected, elen) == 0) return true;
    }
    return false;
}

bool ContainsCaseInsensitive(const char* haystack, const char* needle) {
    if (!haystack || !needle || !*needle) return false;
    const size_t nlen = std::strlen(needle);
    for (const char* p = haystack; *p; ++p) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               std::tolower(static_cast<unsigned char>(p[i])) ==
                   std::tolower(static_cast<unsigned char>(needle[i]))) {
            ++i;
        }
        if (i == nlen) return true;
    }
    return false;
}

bool IsCommittedExecutableCode(void* ptr) {
    if (!ptr) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(ptr, &mbi, sizeof(mbi)) == 0) return false;
    if (mbi.State != MEM_COMMIT) return false;
    if ((mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) return false;
    constexpr DWORD kExecMask =
        PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return (mbi.Protect & kExecMask) != 0;
}

} // namespace

bool Il2CppReflect::Init(HMODULE gameAssembly) {
    if (!gameAssembly) return false;

    module_base_ = reinterpret_cast<uintptr_t>(gameAssembly);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module_base_);
    if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(module_base_ + dos->e_lfanew);
        if (nt->Signature == IMAGE_NT_SIGNATURE) {
            module_size_ = nt->OptionalHeader.SizeOfImage;
        }
    }

    auto resolve = [&](const char* name) { return GetProcAddress(gameAssembly, name); };

    domain_get_ = reinterpret_cast<FnDomainGet>(resolve("il2cpp_domain_get"));
    get_corlib_ = reinterpret_cast<FnGetCorlib>(resolve("il2cpp_get_corlib"));
    thread_get_main_ = reinterpret_cast<FnThreadGetMain>(resolve("mono_thread_get_main"));
    thread_current_ = reinterpret_cast<FnThreadCurrent>(resolve("il2cpp_thread_current"));
    thread_attach_ = reinterpret_cast<FnThreadAttach>(resolve("il2cpp_thread_attach"));
    thread_detach_ = reinterpret_cast<FnThreadDetach>(resolve("il2cpp_thread_detach"));
    domain_get_assemblies_ = reinterpret_cast<FnDomainGetAssemblies>(resolve("il2cpp_domain_get_assemblies"));
    assembly_get_image_ = reinterpret_cast<FnAssemblyGetImage>(resolve("il2cpp_assembly_get_image"));
    image_get_name_ = reinterpret_cast<FnImageGetName>(resolve("il2cpp_image_get_name"));
    class_from_name_ = reinterpret_cast<FnClassFromName>(resolve("il2cpp_class_from_name"));
    class_get_method_from_name_ = reinterpret_cast<FnClassGetMethodFromName>(resolve("il2cpp_class_get_method_from_name"));
    class_get_methods_ = reinterpret_cast<FnClassGetMethods>(resolve("il2cpp_class_get_methods"));
    method_get_name_ = reinterpret_cast<FnMethodGetName>(resolve("il2cpp_method_get_name"));
    method_get_param_count_ = reinterpret_cast<FnMethodGetParamCount>(resolve("il2cpp_method_get_param_count"));
    method_get_param_ = reinterpret_cast<FnMethodGetParam>(resolve("il2cpp_method_get_param"));
    method_get_return_type_ = reinterpret_cast<FnMethodGetReturnType>(resolve("il2cpp_method_get_return_type"));
    type_get_name_ = reinterpret_cast<FnTypeGetName>(resolve("il2cpp_type_get_name"));
    type_get_type_ = reinterpret_cast<FnTypeGetType>(resolve("il2cpp_type_get_type"));
    type_get_class_or_elem_ = reinterpret_cast<FnTypeGetClassOrElem>(resolve("il2cpp_type_get_class_or_element_class"));
    class_from_type_ = reinterpret_cast<FnClassFromType>(resolve("il2cpp_class_from_type"));
    il2cpp_free_ = reinterpret_cast<FnFree>(resolve("il2cpp_free"));
    class_get_field_from_name_ = reinterpret_cast<FnClassGetFieldFromName>(resolve("il2cpp_class_get_field_from_name"));
    class_get_fields_ = reinterpret_cast<FnClassGetFields>(resolve("il2cpp_class_get_fields"));
    field_get_name_ = reinterpret_cast<FnFieldGetName>(resolve("il2cpp_field_get_name"));
    field_get_type_ = reinterpret_cast<FnFieldGetType>(resolve("il2cpp_field_get_type"));
    field_get_flags_ = reinterpret_cast<FnFieldGetFlags>(resolve("il2cpp_field_get_flags"));
    field_get_offset_ = reinterpret_cast<FnFieldGetOffset>(resolve("il2cpp_field_get_offset"));
    field_static_get_value_ = reinterpret_cast<FnFieldStaticGetValue>(resolve("il2cpp_field_static_get_value"));
    class_value_size_ = reinterpret_cast<FnClassValueSize>(resolve("il2cpp_class_value_size"));
    class_array_elem_size_ = reinterpret_cast<FnClassArrayElemSize>(resolve("il2cpp_class_array_element_size"));
    object_header_size_ = reinterpret_cast<FnObjectHeaderSize>(resolve("il2cpp_object_header_size"));
    array_header_size_ = reinterpret_cast<FnArrayHeaderSize>(resolve("il2cpp_array_object_header_size"));
    array_length_ = reinterpret_cast<FnArrayLength>(resolve("il2cpp_array_length"));

    string_chars_ = reinterpret_cast<decltype(string_chars_)>(resolve("il2cpp_string_chars"));
    string_length_ = reinterpret_cast<decltype(string_length_)>(resolve("il2cpp_string_length"));
    string_new_ = reinterpret_cast<decltype(string_new_)>(resolve("il2cpp_string_new"));

    return IsReady();
}

bool Il2CppReflect::IsReady() const {
    return domain_get_ && domain_get_assemblies_ && assembly_get_image_ &&
           image_get_name_ && class_from_name_ && class_get_method_from_name_;
}

bool Il2CppReflect::IsRuntimeInitialized() const {
    if (!IsReady()) return false;
    // Pure read-only probes (single mov instruction each in GameAssembly.dll):
    // Calling il2cpp_domain_get() before il2cpp_init() finishes crashes inside
    // Object::New(il2cpp_defaults.appdomain_class == nullptr).
    if (get_corlib_ && get_corlib_() == nullptr) return false;
    if (thread_get_main_ && thread_get_main_() == nullptr) return false;
    return true;
}

void* Il2CppReflect::AttachCurrentThread() const {
    if (!IsRuntimeInitialized() || !thread_attach_) return nullptr;
    // Avoid attaching (and later detaching) if this thread is already attached.
    if (thread_current_ && thread_current_() != nullptr) return nullptr;
    Il2CppDomain* domain = domain_get_();
    if (!domain) return nullptr;
    return thread_attach_(domain);
}

void Il2CppReflect::DetachThread(void* thread) const {
    if (thread && thread_detach_) {
        thread_detach_(thread);
    }
}

int32_t Il2CppReflect::GetObjectHeaderSize() const {
    if (!object_header_size_) return -1;
    return static_cast<int32_t>(object_header_size_());
}

int32_t Il2CppReflect::GetArrayHeaderSize() const {
    if (!array_header_size_) return -1;
    return static_cast<int32_t>(array_header_size_());
}

uint32_t Il2CppReflect::GetArrayLength(const Il2CppArray* arr) const {
    if (!arr || !array_length_) return 0;
    return array_length_(arr);
}

int32_t Il2CppReflect::GetArrayElementSize(Il2CppClass* elemClass) const {
    if (!elemClass) return -1;
    // Ensure Class::Init has executed before querying il2cpp_class_array_element_size,
    // which reads klass->instance_size directly without calling Class::Init.
    if (class_get_fields_) {
        void* iter = nullptr;
        (void)class_get_fields_(elemClass, &iter);
    }
    if (class_array_elem_size_) {
        int32_t sz = class_array_elem_size_(elemClass);
        if (sz > 0) return sz;
    }
    if (class_value_size_) {
        uint32_t align = 0;
        return class_value_size_(elemClass, &align);
    }
    return -1;
}

std::u16string_view Il2CppReflect::ReadString(const Il2CppString* str) const {
    if (!str || !CanReadStrings()) return {};
    const int32_t length = string_length_(str);
    if (length <= 0) return {};
    const char16_t* chars = string_chars_(str);
    return chars ? std::u16string_view(chars, static_cast<size_t>(length)) : std::u16string_view{};
}

Il2CppString* Il2CppReflect::CreateString(const char* utf8) const {
    if (!string_new_) return nullptr;
    return string_new_(utf8 ? utf8 : "");
}

const Il2CppImage* Il2CppReflect::GetCorlib() const {
    if (!IsRuntimeInitialized()) return nullptr;
    if (get_corlib_) {
        const Il2CppImage* corlib = get_corlib_();
        if (corlib) return corlib;
    }
    return FindImage("mscorlib.dll");
}

const Il2CppImage* Il2CppReflect::FindImage(const char* imageName) const {
    if (!IsRuntimeInitialized() || !imageName) return nullptr;
    Il2CppDomain* domain = domain_get_();
    if (!domain) return nullptr;

    size_t count = 0;
    const Il2CppAssembly** assemblies = domain_get_assemblies_(domain, &count);
    if (!assemblies || count == 0) return nullptr;

    for (size_t i = 0; i < count; ++i) {
        const Il2CppImage* img = assembly_get_image_(assemblies[i]);
        if (!img) continue;
        if (ImageNameMatches(image_get_name_(img), imageName)) {
            return img;
        }
    }
    return nullptr;
}

Il2CppClass* Il2CppReflect::FindClass(const Il2CppImage* image, const char* ns, const char* className) const {
    if (!IsReady() || !image || !className) return nullptr;
    return class_from_name_(image, ns ? ns : "", className);
}

const MethodInfo* Il2CppReflect::FindMethodInfo(const Il2CppImage* image,
                                                const char* ns,
                                                const char* className,
                                                const char* methodName,
                                                int paramCount) const {
    Il2CppClass* klass = FindClass(image, ns, className);
    if (!klass) {
        PerfFixLog("[WARN] Class not found: %s.%s", ns ? ns : "", className);
        return nullptr;
    }
    const MethodInfo* mi = class_get_method_from_name_(klass, methodName, paramCount);
    if (!mi) {
        PerfFixLog("[WARN] Method not found: %s.%s::%s (params=%d)",
                   ns ? ns : "", className, methodName, paramCount);
    }
    return mi;
}

bool Il2CppReflect::ValidateMethodPtr(void* fnPtr, const char* label) const {
    if (!fnPtr) {
        PerfFixLog("[WARN] Null method pointer for %s", label);
        return false;
    }
    uintptr_t addr = reinterpret_cast<uintptr_t>(fnPtr);
    if (module_size_ > 0 && (addr < module_base_ || addr >= module_base_ + module_size_)) {
        if (IsCommittedExecutableCode(fnPtr)) {
            PerfFixLog("[INFO] Resolved %s -> 0x%llx (external executable trampoline outside GameAssembly.dll)",
                       label,
                       static_cast<unsigned long long>(addr));
            return true;
        }
        PerfFixLog("[WARN] Method pointer 0x%llx outside GameAssembly.dll and not executable for %s",
                   static_cast<unsigned long long>(addr), label);
        return false;
    }
    PerfFixLog("[OK] Resolved %s -> 0x%llx (RVA 0x%llx)",
               label,
               static_cast<unsigned long long>(addr),
               static_cast<unsigned long long>(addr - module_base_));
    return true;
}

void* Il2CppReflect::GetValidatedMethodPointer(const MethodInfo* mi, const char* label) const {
    if (!mi) return nullptr;
    void* fnPtr = *reinterpret_cast<void* const*>(mi);
    return ValidateMethodPtr(fnPtr, label ? label : "<method>") ? fnPtr : nullptr;
}

void* Il2CppReflect::ResolveMethodPointer(const Il2CppImage* image,
                                          const char* ns,
                                          const char* className,
                                          const char* methodName,
                                          int paramCount) const {
    const MethodInfo* mi = FindMethodInfo(image, ns, className, methodName, paramCount);
    if (!mi) return nullptr;
    char label[256]{};
    std::snprintf(label, sizeof(label), "%s.%s::%s(%d)", ns ? ns : "", className, methodName, paramCount);
    return GetValidatedMethodPointer(mi, label);
}

void* Il2CppReflect::ResolveMethodByFirstParamType(const Il2CppImage* image,
                                                   const char* ns,
                                                   const char* className,
                                                   const char* methodName,
                                                   int paramCount,
                                                   const char* firstParamTypeName) const {
    if (!class_get_methods_ || !method_get_name_ || !method_get_param_count_ ||
        !method_get_param_ || !type_get_name_) {
        return nullptr;
    }

    Il2CppClass* klass = FindClass(image, ns, className);
    if (!klass) {
        PerfFixLog("[WARN] Class not found: %s.%s", ns ? ns : "", className);
        return nullptr;
    }

    void* iter = nullptr;
    while (const MethodInfo* mi = class_get_methods_(klass, &iter)) {
        const char* mn = method_get_name_(mi);
        if (!mn || std::strcmp(mn, methodName) != 0) continue;
        if (static_cast<int>(method_get_param_count_(mi)) != paramCount) continue;

        const Il2CppType* t0 = method_get_param_(mi, 0);
        if (!t0) continue;
        char* tname = type_get_name_(t0);
        bool match = (tname && std::strcmp(tname, firstParamTypeName) == 0);
        if (tname && il2cpp_free_) {
            il2cpp_free_(tname);
        }
        if (match) {
            char label[256]{};
            std::snprintf(label, sizeof(label), "%s.%s::%s(%s, ...)",
                          ns ? ns : "", className, methodName, firstParamTypeName);
            return GetValidatedMethodPointer(mi, label);
        }
    }

    PerfFixLog("[WARN] Overload not found: %s.%s::%s(%s, ... params=%d)",
               ns ? ns : "", className, methodName, firstParamTypeName, paramCount);
    return nullptr;
}

void* Il2CppReflect::ResolveMethodByParamTypeSubstring(const Il2CppImage* image,
                                                       const char* ns,
                                                       const char* className,
                                                       const char* methodName,
                                                       int paramCount,
                                                       uint32_t paramIndex,
                                                       const char* typeNameSubstring) const {
    if (!class_get_methods_ || !method_get_name_ || !method_get_param_count_ ||
        !method_get_param_ || !type_get_name_ || !typeNameSubstring) {
        return nullptr;
    }

    Il2CppClass* klass = FindClass(image, ns, className);
    if (!klass) {
        PerfFixLog("[WARN] Class not found: %s.%s", ns ? ns : "", className);
        return nullptr;
    }

    void* iter = nullptr;
    while (const MethodInfo* mi = class_get_methods_(klass, &iter)) {
        const char* mn = method_get_name_(mi);
        if (!mn || std::strcmp(mn, methodName) != 0) continue;
        if (static_cast<int>(method_get_param_count_(mi)) != paramCount) continue;
        if (paramIndex >= static_cast<uint32_t>(paramCount)) continue;

        const Il2CppType* tp = method_get_param_(mi, paramIndex);
        if (!tp) continue;
        char* tname = type_get_name_(tp);
        bool match = (tname && std::strstr(tname, typeNameSubstring) != nullptr);
        if (tname && il2cpp_free_) {
            il2cpp_free_(tname);
        }
        if (match) {
            char label[256]{};
            std::snprintf(label, sizeof(label), "%s.%s::%s(param[%u]~%s, params=%d)",
                          ns ? ns : "", className, methodName, paramIndex, typeNameSubstring, paramCount);
            return GetValidatedMethodPointer(mi, label);
        }
    }

    PerfFixLog("[WARN] Overload not found: %s.%s::%s(param[%u]~%s, params=%d)",
               ns ? ns : "", className, methodName, paramIndex, typeNameSubstring, paramCount);
    return nullptr;
}

void* Il2CppReflect::ResolveUniqueMethodByParamTypeSubstrings(Il2CppClass* klass,
                                                              int paramCount,
                                                              const char* const* typeSubstrings,
                                                              const char* label) const {
    if (!klass || paramCount < 0 || (paramCount > 0 && !typeSubstrings) ||
        !class_get_methods_ || !method_get_param_count_ || !method_get_param_ || !type_get_name_) {
        return nullptr;
    }

    const MethodInfo* matched = nullptr;
    int matchCount = 0;
    void* iter = nullptr;
    while (const MethodInfo* mi = class_get_methods_(klass, &iter)) {
        if (static_cast<int>(method_get_param_count_(mi)) != paramCount) continue;
        bool allMatch = true;
        for (int i = 0; i < paramCount; ++i) {
            const Il2CppType* tp = method_get_param_(mi, static_cast<uint32_t>(i));
            if (!tp) {
                allMatch = false;
                break;
            }
            char* tname = type_get_name_(tp);
            const bool ok = (tname && typeSubstrings[i] && std::strstr(tname, typeSubstrings[i]) != nullptr);
            if (tname && il2cpp_free_) {
                il2cpp_free_(tname);
            }
            if (!ok) {
                allMatch = false;
                break;
            }
        }
        if (allMatch) {
            matched = mi;
            ++matchCount;
        }
    }

    if (matchCount != 1 || !matched) {
        PerfFixLog("[WARN] Structural method match failed for %s (matches=%d, params=%d)",
                   label ? label : "?", matchCount, paramCount);
        return nullptr;
    }

    const char* mn = method_get_name_ ? method_get_name_(matched) : "?";
    char fullLabel[256]{};
    std::snprintf(fullLabel, sizeof(fullLabel), "%s -> %s(%d)",
                  label ? label : "?", mn ? mn : "?", paramCount);
    return GetValidatedMethodPointer(matched, fullLabel);
}

FieldInfo* Il2CppReflect::FindField(Il2CppClass* klass, const char* fieldName) const {
    if (!klass || !fieldName || !class_get_field_from_name_) return nullptr;
    return class_get_field_from_name_(klass, fieldName);
}

int32_t Il2CppReflect::GetFieldOffset(FieldInfo* field) const {
    if (!field || !field_get_offset_) return -1;
    return static_cast<int32_t>(field_get_offset_(field));
}

int32_t Il2CppReflect::ResolveFieldOffset(Il2CppClass* klass, const char* fieldName) const {
    return GetFieldOffset(FindField(klass, fieldName));
}

int32_t Il2CppReflect::FindInstanceFieldOffsetByClass(Il2CppClass* ownerClass,
                                                      Il2CppClass* targetFieldClass) const {
    if (!ownerClass || !targetFieldClass || !class_get_fields_ ||
        !field_get_type_ || !field_get_offset_ || !class_from_type_) {
        return -1;
    }
    void* iter = nullptr;
    while (FieldInfo* fi = class_get_fields_(ownerClass, &iter)) {
        if (field_get_flags_ && (field_get_flags_(fi) & kFieldAttrStatic) != 0) {
            continue;
        }
        const Il2CppType* ft = field_get_type_(fi);
        if (!ft) continue;
        if (class_from_type_(ft) == targetFieldClass) {
            return static_cast<int32_t>(field_get_offset_(fi));
        }
    }
    return -1;
}

bool Il2CppReflect::FindInstanceFieldWithMethod(Il2CppClass* ownerClass,
                                                const char* methodName,
                                                int paramCount,
                                                int32_t& outOffset,
                                                void*& outMethodPtr,
                                                const char* label) const {
    outOffset = -1;
    outMethodPtr = nullptr;
    if (!ownerClass || !methodName || !class_get_fields_ || !field_get_type_ ||
        !field_get_offset_ || !class_from_type_ || !class_get_method_from_name_) {
        return false;
    }
    int matches = 0;
    int32_t foundOff = -1;
    const MethodInfo* foundMi = nullptr;
    void* iter = nullptr;
    while (FieldInfo* fi = class_get_fields_(ownerClass, &iter)) {
        if (field_get_flags_ && (field_get_flags_(fi) & kFieldAttrStatic) != 0) {
            continue;
        }
        const Il2CppType* ft = field_get_type_(fi);
        if (!ft) continue;
        Il2CppClass* fieldCls = class_from_type_(ft);
        if (!fieldCls) continue;
        const MethodInfo* mi = class_get_method_from_name_(fieldCls, methodName, paramCount);
        if (!mi) continue;
        foundOff = static_cast<int32_t>(field_get_offset_(fi));
        foundMi = mi;
        ++matches;
    }
    if (matches != 1 || !foundMi || foundOff < 0) {
        PerfFixLog("[WARN] Field-method match failed for %s::%s(%d) (matches=%d)",
                   label ? label : "?", methodName, paramCount, matches);
        return false;
    }
    char fullLabel[256]{};
    std::snprintf(fullLabel, sizeof(fullLabel), "%s -> %s(%d)",
                  label ? label : "?", methodName, paramCount);
    void* ptr = GetValidatedMethodPointer(foundMi, fullLabel);
    if (!ptr) return false;
    outOffset = foundOff;
    outMethodPtr = ptr;
    return true;
}

int Il2CppReflect::CollectInstanceFloatFieldOffsets(Il2CppClass* klass,
                                                    int32_t* outOffsets,
                                                    int maxCount) const {
    if (!klass || !outOffsets || maxCount <= 0 ||
        !class_get_fields_ || !field_get_type_ || !field_get_offset_ || !type_get_type_) {
        return 0;
    }
    int count = 0;
    void* iter = nullptr;
    while (FieldInfo* fi = class_get_fields_(klass, &iter)) {
        if (field_get_flags_ && (field_get_flags_(fi) & kFieldAttrStatic) != 0) {
            continue;
        }
        const Il2CppType* ft = field_get_type_(fi);
        if (!ft) continue;
        if (type_get_type_(ft) == kIl2CppTypeR4) {
            if (count < maxCount) {
                outOffsets[count++] = static_cast<int32_t>(field_get_offset_(fi));
            }
        }
    }
    return count;
}

Il2CppClass* Il2CppReflect::GetFieldClass(FieldInfo* field) const {
    if (!field || !field_get_type_ || !class_from_type_) return nullptr;
    const Il2CppType* t = field_get_type_(field);
    return t ? class_from_type_(t) : nullptr;
}

Il2CppClass* Il2CppReflect::GetMethodReturnClass(const MethodInfo* mi) const {
    if (!mi || !method_get_return_type_ || !class_from_type_) return nullptr;
    const Il2CppType* rt = method_get_return_type_(mi);
    return rt ? class_from_type_(rt) : nullptr;
}

bool Il2CppReflect::ResolveEnumInt32(Il2CppClass* enumClass, const char* literalName, int32_t& outValue) const {
    if (!enumClass || !literalName || !class_get_field_from_name_ || !field_static_get_value_) {
        return false;
    }
    FieldInfo* fi = class_get_field_from_name_(enumClass, literalName);
    if (!fi) return false;
    if (field_get_flags_) {
        constexpr int kEnumLiteralMask = kFieldAttrStatic | kFieldAttrLiteral;
        const int flags = field_get_flags_(fi);
        if ((flags & kEnumLiteralMask) != kEnumLiteralMask) {
            return false;
        }
    }
    int32_t val = 0;
    field_static_get_value_(fi, &val);
    outValue = val;
    return true;
}

bool Il2CppReflect::InspectRingBufferFields(Il2CppClass* rbClass,
                                            Il2CppClass* elemClass,
                                            RingBufferFields& out) const {
    out = RingBufferFields{};
    if (!rbClass || !class_get_fields_ || !field_get_type_ || !field_get_offset_ || !type_get_type_) {
        return false;
    }

    int intCount = 0;
    int arrCount = 0;
    void* iter = nullptr;
    while (FieldInfo* fi = class_get_fields_(rbClass, &iter)) {
        if (field_get_flags_ && (field_get_flags_(fi) & kFieldAttrStatic) != 0) {
            continue;
        }
        const Il2CppType* ft = field_get_type_(fi);
        if (!ft) continue;

        const int tkind = type_get_type_(ft);
        const int32_t off = static_cast<int32_t>(field_get_offset_(fi));
        const char* fname = field_get_name_ ? field_get_name_(fi) : nullptr;

        if (tkind == kIl2CppTypeSzArray) {
            bool elemMatches = true;
            if (elemClass && type_get_class_or_elem_) {
                Il2CppClass* actualElem = type_get_class_or_elem_(ft);
                if (actualElem && actualElem != elemClass) {
                    elemMatches = false;
                }
            }
            if (elemMatches) {
                out.offArray = off;
                ++arrCount;
            }
        } else if (tkind == kIl2CppTypeI4) {
            if (intCount == 0) out.offIntA = off;
            else if (intCount == 1) out.offIntB = off;
            ++intCount;

            if (fname) {
                if (ContainsCaseInsensitive(fname, "write")) {
                    out.offWriteIndex = off;
                } else if (ContainsCaseInsensitive(fname, "read")) {
                    out.offReadIndex = off;
                }
            }
        }
    }

    // Require exact structural match: 1 matching T[] backing array and 2 int32 cursors
    if (arrCount != 1 || intCount != 2) {
        out = RingBufferFields{};
        return false;
    }
    return out.HasArrayAndTwoInts();
}

bool Il2CppReflect::InspectGameSceneAudioTracker(Il2CppClass* gameSceneClass,
                                                 Il2CppClass* threadClass,
                                                 Il2CppClass* mreClass,
                                                 mousefix::AudioClockTrackerLayout& out) const {
    out = mousefix::AudioClockTrackerLayout{};
    if (!gameSceneClass || !threadClass || !mreClass ||
        !class_get_fields_ || !field_get_type_ || !field_get_offset_ ||
        !type_get_type_ || !class_from_type_) {
        return false;
    }

    int matchCount = 0;
    mousefix::AudioClockTrackerLayout best{};

    void* sceneIter = nullptr;
    while (FieldInfo* gf = class_get_fields_(gameSceneClass, &sceneIter)) {
        if (field_get_flags_ && (field_get_flags_(gf) & kFieldAttrStatic) != 0) {
            continue;
        }
        const Il2CppType* gft = field_get_type_(gf);
        if (!gft || type_get_type_(gft) != kIl2CppTypeClass) continue;

        Il2CppClass* candClass = class_from_type_(gft);
        if (!candClass || candClass == gameSceneClass ||
            candClass == threadClass || candClass == mreClass) {
            continue;
        }

        int threadCount = 0;
        int mreCount = 0;
        int boolCount = 0;
        int innerDispCount = 0;
        mousefix::AudioClockTrackerLayout cand{};
        cand.offGameSceneTracker = static_cast<int32_t>(field_get_offset_(gf));

        void* candIter = nullptr;
        while (FieldInfo* cf = class_get_fields_(candClass, &candIter)) {
            if (field_get_flags_ && (field_get_flags_(cf) & kFieldAttrStatic) != 0) {
                continue;
            }
            const Il2CppType* cft = field_get_type_(cf);
            if (!cft) continue;

            const int tkind = type_get_type_(cft);
            const int32_t off = static_cast<int32_t>(field_get_offset_(cf));

            if (tkind == kIl2CppTypeBoolean) {
                cand.offIsRunning = off;
                ++boolCount;
            } else if (tkind == kIl2CppTypeClass) {
                Il2CppClass* fCls = class_from_type_(cft);
                if (fCls == threadClass) {
                    cand.offThread = off;
                    ++threadCount;
                } else if (fCls == mreClass) {
                    cand.offMre = off;
                    ++mreCount;
                } else if (fCls && fCls != candClass && class_get_method_from_name_) {
                    // Optional: inspect nested wrapper for a unique IDisposable (Dispose(0)) FMOD handle
                    int subDispCount = 0;
                    int32_t subOff = -1;
                    void* subFn = nullptr;
                    void* subIter = nullptr;
                    while (FieldInfo* sf = class_get_fields_(fCls, &subIter)) {
                        if (field_get_flags_ && (field_get_flags_(sf) & kFieldAttrStatic) != 0) {
                            continue;
                        }
                        const Il2CppType* sft = field_get_type_(sf);
                        if (!sft || type_get_type_(sft) != kIl2CppTypeClass) continue;
                        Il2CppClass* subCls = class_from_type_(sft);
                        if (!subCls || subCls == fCls || subCls == candClass) continue;
                        const MethodInfo* miDisp = class_get_method_from_name_(subCls, "Dispose", 0);
                        if (!miDisp) continue;
                        void* fnPtr = *reinterpret_cast<void* const*>(miDisp);
                        uintptr_t addr = reinterpret_cast<uintptr_t>(fnPtr);
                        const bool inGameAsm = (module_size_ == 0 ||
                                                (addr >= module_base_ && addr < module_base_ + module_size_));
                        if (fnPtr && (inGameAsm || IsCommittedExecutableCode(fnPtr))) {
                            subOff = static_cast<int32_t>(field_get_offset_(sf));
                            subFn = fnPtr;
                            ++subDispCount;
                        }
                    }
                    if (subDispCount == 1) {
                        cand.offInner = off;
                        cand.offInnerDisposable = subOff;
                        cand.fnInnerDispose = subFn;
                        ++innerDispCount;
                    }
                }
            }
        }

        if (threadCount == 1 && mreCount == 1 && boolCount == 1 && cand.IsValid()) {
            if (innerDispCount != 1) {
                // Keep thread cleanup even if inner disposable wrapper shape changes in future patches
                cand.offInner = -1;
                cand.offInnerDisposable = -1;
                cand.fnInnerDispose = nullptr;
            }
            best = cand;
            ++matchCount;
        }
    }

    if (matchCount != 1) {
        return false;
    }

    out = best;
    return true;
}

bool Il2CppReflect::CollectInstanceFieldOffsetsByClass(Il2CppClass* ownerClass,
                                                       Il2CppClass* targetFieldClass,
                                                       mousefix::RenderTextureFieldList& out) const {
    out = mousefix::RenderTextureFieldList{};
    if (!ownerClass || !targetFieldClass ||
        !class_get_fields_ || !field_get_type_ || !field_get_offset_ ||
        !type_get_type_ || !class_from_type_) {
        return false;
    }

    void* iter = nullptr;
    while (FieldInfo* fi = class_get_fields_(ownerClass, &iter)) {
        if (field_get_flags_ && (field_get_flags_(fi) & kFieldAttrStatic) != 0) {
            continue;
        }
        const Il2CppType* ft = field_get_type_(fi);
        if (!ft || type_get_type_(ft) != kIl2CppTypeClass) continue;
        Il2CppClass* fieldCls = class_from_type_(ft);
        if (fieldCls == targetFieldClass) {
            out.AddOffset(static_cast<int32_t>(field_get_offset_(fi)));
        }
    }

    return out.IsValid();
}
