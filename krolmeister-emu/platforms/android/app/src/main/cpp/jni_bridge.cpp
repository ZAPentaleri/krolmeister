// Part of the Krolmeister Project (2019-2026).

// JNI entry points: the only place where the portable core meets Android (DD-006).
#include <jni.h>

#include <cstring>
#include <memory>
#include <mutex>
#include <string>

#include "media/media.h"
#if KROL_EMULATION
#include "lua/luagame.h"
#endif
#include "archive/package.h"

using namespace krol;

namespace {

struct PackageHandle {
    std::mutex lock;
    std::unique_ptr<GamePackage> package;
};

#if KROL_EMULATION
struct VideoHandle {
    std::mutex lock;
    std::unique_ptr<Video> video;
};
#endif

std::string toString(JNIEnv* env, jstring s) {
    const char* chars = env->GetStringUTFChars(s, nullptr);
    std::string out(chars ? chars : "");
    if (chars) env->ReleaseStringUTFChars(s, chars);
    return out;
}

void throwJava(JNIEnv* env, const char* message) {
    jclass cls = env->FindClass("java/lang/RuntimeException");
    if (cls) env->ThrowNew(cls, message);
}

// Runs fn, turning any C++ exception into a Java RuntimeException.
template <typename T, typename Fn>
T guarded(JNIEnv* env, T fallback, Fn fn) {
    try {
        return fn();
    } catch (const std::exception& ex) {
        throwJava(env, ex.what());
    } catch (...) {
        throwJava(env, "unknown native error");
    }
    return fallback;
}

jobjectArray toStringArray(JNIEnv* env, const std::vector<std::string>& items) {
    jclass cls = env->FindClass("java/lang/String");
    jobjectArray out = env->NewObjectArray(jsize(items.size()), cls, nullptr);
    for (size_t i = 0; i < items.size(); ++i) {
        // Names inside game data are single-byte; map each byte to one character
        // so nothing is rejected as malformed UTF-8.
        std::u16string wide(items[i].size(), u' ');
        for (size_t k = 0; k < items[i].size(); ++k) wide[k] = char16_t(uint8_t(items[i][k]));
        jstring s = env->NewString(reinterpret_cast<const jchar*>(wide.data()), jsize(wide.size()));
        env->SetObjectArrayElement(out, jsize(i), s);
        env->DeleteLocalRef(s);
    }
    return out;
}

jintArray toArgb(JNIEnv* env, const Image& img, jintArray outSize) {
    const size_t count = size_t(img.width) * img.height;
    std::vector<jint> argb(count);
    const uint8_t* p = img.rgba.data();
    for (size_t i = 0; i < count; ++i, p += 4) {
        argb[i] = jint((uint32_t(p[3]) << 24) | (uint32_t(p[0]) << 16) | (uint32_t(p[1]) << 8) | uint32_t(p[2]));
    }
    const jint dims[2] = {jint(img.width), jint(img.height)};
    env->SetIntArrayRegion(outSize, 0, 2, dims);
    jintArray out = env->NewIntArray(jsize(count));
    if (out) env->SetIntArrayRegion(out, 0, jsize(count), argb.data());
    return out;
}

#if KROL_EMULATION
const char* kindOf(const CifTree& tree, const CifEntry& e) {
    if (e.size == 0) return "empty";
    if (e.type == uint32_t(CifType::Image)) return "image";
    if (e.type == uint32_t(CifType::Overlay)) return tree.flat() ? "image" : "marker";
    if (e.type == uint32_t(CifType::XSheet)) return "xsheet";
    if (e.type == uint32_t(CifType::Script)) return "script";
    return "other";
}

VideoHandle* vid(jlong handle) { return reinterpret_cast<VideoHandle*>(handle); }
#endif

PackageHandle* pkg(jlong handle) { return reinterpret_cast<PackageHandle*>(handle); }

}  // namespace

#define JNI_FN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_##name

JNI_FN(jstring, version)(JNIEnv* env, jobject) {
    return env->NewStringUTF("native engine 0.2.0");
}

JNI_FN(jlong, openPackage)(JNIEnv* env, jobject, jint fd) {
    return guarded<jlong>(env, 0, [&] {
        auto handle = std::make_unique<PackageHandle>();
        handle->package = std::make_unique<GamePackage>(openFileDescriptor(fd, true));
        return reinterpret_cast<jlong>(handle.release());
    });
}

JNI_FN(void, closePackage)(JNIEnv*, jobject, jlong handle) {
    delete pkg(handle);
}

JNI_FN(jobjectArray, gameInfo)(JNIEnv* env, jobject, jlong handle) {
    return guarded<jobjectArray>(env, nullptr, [&] {
        const GameInfo& info = pkg(handle)->package->info();
        jobjectArray out = toStringArray(env, {info.id, info.title, std::to_string(info.number), std::to_string(info.year), info.canonical});
        // (A NEO game's manifest is UTF-8 throughout: its title is read as such.)
        if (out && pkg(handle)->package->manifest()["format"].str() == "krolmeister-neo") {
            jstring title = env->NewStringUTF(info.title.c_str());
            if (title) {
                env->SetObjectArrayElement(out, 1, title);
                env->DeleteLocalRef(title);
            } else {
                env->ExceptionClear();
            }
        }
        return out;
    });
}

// The picture the package's manifest names as its game's icon ("icon", as a NEO game's has), as ARGB pixels, its width
// and height written into outSize; null when it names none or the picture cannot be read.
JNI_FN(jintArray, packageIcon)(JNIEnv* env, jobject, jlong handle, jintArray outSize) {
    try {
        std::lock_guard<std::mutex> hold(pkg(handle)->lock);
        const GamePackage& package = *pkg(handle)->package;
        const std::string path = package.manifest()["icon"].str();
        if (path.empty() || !outSize || env->GetArrayLength(outSize) < 2) return nullptr;
        const ZipArchive::Member* member = package.zip().find(path);
        if (!member) return nullptr;
        const Image image = decodePngFile(package.zip().open(*member)->readAll());
        if (image.width == 0 || image.height == 0) return nullptr;
        return toArgb(env, image, outSize);
    } catch (const std::exception&) {
    }
    return nullptr;
}

// Clear saved state (DD-035): what in the game's folder of saves takes it back to where it was last left, as kind
// and name (see LuaGame::KeptState; kind "" when nothing does); with remove, those files are removed too.
JNI_FN(jobjectArray, keptState)(JNIEnv* env, jobject, jlong handle, jstring folder, jboolean remove) {
#if KROL_EMULATION
    return guarded<jobjectArray>(env, nullptr, [&] {
        std::lock_guard<std::mutex> hold(pkg(handle)->lock);
        const lua::LuaGame::KeptState state = lua::LuaGame::keptState(*pkg(handle)->package, toString(env, folder), remove == JNI_TRUE);
        return toStringArray(env, {state.kind, state.name});
    });
#else
    // (A NEO game keeps its progress only in its own saved games: nothing else takes it back.)
    (void)handle, (void)folder, (void)remove;
    return toStringArray(env, {"", ""});
#endif
}

// The package browser's reading of the original games' files (BrowserActivity), in the emulation flavors only.
#if KROL_EMULATION

JNI_FN(jobjectArray, listFolder)(JNIEnv* env, jobject, jlong handle, jstring folder) {
    return guarded<jobjectArray>(env, nullptr, [&] {
        std::lock_guard<std::mutex> hold(pkg(handle)->lock);
        return toStringArray(env, pkg(handle)->package->list(toString(env, folder)));
    });
}

// One line per entry: name, kind, width, height, size, separated by tabs.
JNI_FN(jobjectArray, listTree)(JNIEnv* env, jobject, jlong handle, jstring path) {
    return guarded<jobjectArray>(env, nullptr, [&] {
        std::lock_guard<std::mutex> hold(pkg(handle)->lock);
        auto tree = pkg(handle)->package->tree(toString(env, path));
        std::vector<std::string> rows;
        rows.reserve(tree->entries().size());
        for (const CifEntry& e : tree->entries()) {
            rows.push_back(e.name + "\t" + kindOf(*tree, e) + "\t" + std::to_string(e.width) + "\t" +
                           std::to_string(e.height) + "\t" + std::to_string(e.size));
        }
        return toStringArray(env, rows);
    });
}

JNI_FN(jintArray, decodeTreeImage)(JNIEnv* env, jobject, jlong handle, jstring path, jint index, jintArray outSize) {
    return guarded<jintArray>(env, nullptr, [&] {
        std::lock_guard<std::mutex> hold(pkg(handle)->lock);
        auto tree = pkg(handle)->package->tree(toString(env, path));
        if (index < 0 || size_t(index) >= tree->entries().size()) throw Error("no such archive entry");
        const CifEntry& e = tree->entries()[size_t(index)];
        return toArgb(env, decodeImage(e, tree->load(e)), outSize);
    });
}

// A short plain-text description of a non-image entry.
JNI_FN(jstring, describeTreeEntry)(JNIEnv* env, jobject, jlong handle, jstring path, jint index) {
    return guarded<jstring>(env, nullptr, [&] {
        std::lock_guard<std::mutex> hold(pkg(handle)->lock);
        auto tree = pkg(handle)->package->tree(toString(env, path));
        if (index < 0 || size_t(index) >= tree->entries().size()) throw Error("no such archive entry");
        const CifEntry& e = tree->entries()[size_t(index)];
        const Bytes data = tree->load(e);
        std::string text = e.name + "\n" + std::to_string(data.size()) + " bytes unpacked\n";
        static const uint8_t kLua[4] = {0x1B, 'L', 'u', 'a'};
        if (data.size() >= 12 && std::memcmp(data.data(), "DATA", 4) == 0) {
            text += "Chunk file, form " + std::string(reinterpret_cast<const char*>(&data[8]), 4) + "\nChunks:";
            size_t p = 12;
            int shown = 0;
            while (p + 8 <= data.size() && shown < 200) {
                const uint32_t size = be32(&data[p + 4]);
                std::string id;
                for (int k = 0; k < 4; ++k) id.push_back(data[p + k] >= 32 && data[p + k] < 127 ? char(data[p + k]) : ' ');
                // A nested form keeps its chunks inside; step into it instead of over it.
                if (id == "DATA" && p + 12 <= data.size()) {
                    text += "\n  [" + std::string(reinterpret_cast<const char*>(&data[p + 8]), 4) + "]";
                    p += 12;
                    continue;
                }
                text += "\n  " + id + " (" + std::to_string(size) + ")";
                p += 8 + size + (size & 1);
                ++shown;
            }
        } else if (data.size() >= 12 && std::memcmp(data.data(), kLua, 4) == 0) {
            text += "Lua " + std::to_string(data[4] >> 4) + "." + std::to_string(data[4] & 15) + " bytecode, " +
                    std::to_string(data[8]) + "-byte sizes";
        } else if (data.size() >= 6 && std::memcmp(data.data(), "XSHEET", 6) == 0) {
            text += "XSheet animation sheet";
        } else {
            text += "Unrecognized content";
        }
        return env->NewStringUTF(text.c_str());
    });
}

// Fills outFormat with {sample rate, channels} and returns interleaved 16-bit samples.
JNI_FN(jshortArray, decodeSound)(JNIEnv* env, jobject, jlong handle, jstring path, jintArray outFormat) {
    return guarded<jshortArray>(env, nullptr, [&] {
        Bytes file;
        {
            std::lock_guard<std::mutex> hold(pkg(handle)->lock);
            file = pkg(handle)->package->open(toString(env, path))->readAll();
        }
        const Sound sound = decodeHis(file);
        const jint format[2] = {jint(sound.sampleRate), jint(sound.channels)};
        env->SetIntArrayRegion(outFormat, 0, 2, format);
        jshortArray out = env->NewShortArray(jsize(sound.samples.size()));
        if (out) env->SetShortArrayRegion(out, 0, jsize(sound.samples.size()), sound.samples.data());
        return out;
    });
}

// Fills outInfo with {width, height, frame count, frame time in ms}.
JNI_FN(jlong, openVideo)(JNIEnv* env, jobject, jlong handle, jstring path, jintArray outInfo) {
    return guarded<jlong>(env, 0, [&] {
        std::lock_guard<std::mutex> hold(pkg(handle)->lock);
        auto video = std::make_unique<VideoHandle>();
        video->video = openVideo(pkg(handle)->package->open(toString(env, path)));
        const jint info[4] = {jint(video->video->width()), jint(video->video->height()),
                              jint(video->video->frameCount()), jint(video->video->frameTimeMs())};
        env->SetIntArrayRegion(outInfo, 0, 4, info);
        return reinterpret_cast<jlong>(video.release());
    });
}

JNI_FN(jintArray, videoFrame)(JNIEnv* env, jobject, jlong handle, jint frame) {
    return guarded<jintArray>(env, nullptr, [&] {
        std::lock_guard<std::mutex> hold(vid(handle)->lock);
        jintArray size = env->NewIntArray(2);
        return toArgb(env, vid(handle)->video->frame(uint32_t(frame)), size);
    });
}

JNI_FN(void, closeVideo)(JNIEnv*, jobject, jlong handle) {
    delete vid(handle);
}
#endif
