// Part of the Krolmeister Project (2019-2026).
// NEO's 3D models (runtime/56_panoramas_and_models.lua). A model is read once from its file in the game:
//   .obj    OBJ: positions, texture points and normals; faces of any number of corners (made triangles);
//           its parts are its objects and groups (o, g), its materials from the MTL files it names (Kd, d or Tr,
//           map_Kd: a PNG)
//   .gltf   glTF 2.0: the scene's nodes (matrix, or translation, rotation and scale), their meshes' triangles,
//   .glb    positions, normals, the first texture points, indices; buffers in .bin files, in data: addresses or in
//           the .glb itself; materials' base color and base color texture (PNG, in a file, a data: address or a
//           buffer); a part is a node with a mesh (its name, else its mesh's)
// It is drawn in software into a rectangle of the screen: centered and fitted, turned (yaw about its own up, then
// pitch about the screen's across, then roll about the line of sight), zoomed, seen in perspective, each point
// nearest the eye kept (a depth buffer), textured (read with its four neighbors weighed, the perspective kept),
// lit by one light and an ambient share at each corner and blended between (both sides of a face lit alike), see-
// through points (under half cover) cut out. The last picture drawn for each slot is kept with each point's
// triangle, for picking, and laid again while nothing about it changes.
//   host.model_info(path) -> { triangles, vertices, parts, materials, missing, size, center, radius } | nil, why
//   host.model_draw(path, x, y, w, h[, opts]) -> drawn
//       opts: yaw, pitch, roll (degrees), zoom (1: fitted), pan_x, pan_y (shares of its size), fov (degrees, 30),
//       hidden (part names), tint ({ part = { r, g, b, a } }), light ({ x, y, z }, toward the light, in the view),
//       ambient (0 to 1), opacity (0 to 255), plain (no textures or colors: a sketch), slot (a name for the picture kept;
//       the path when none)
//   host.model_pick(slot, x, y) -> part, x, y, z, nx, ny, nz, material   what is at a point of the screen, in the
//       model's own units (its point and the face's normal); nothing where no part is
//   host.model_project(slot, x, y, z) -> sx, sy, seen   where a point of the model is drawn, and whether it is the
//       nearest thing there (not hidden behind another part)
//   host.model_seen(slot) -> { part = { x, y, w, h, px, py, count } }   where each part shows in the picture
#include "models.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "../base/json.h"
#include "../media/media.h"
#include "neogame.h"
#include "pixels.h"

namespace krol::neo {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180;

struct Vertex {
    float p[3] = {0, 0, 0};
    float t[2] = {0, 0};
    float n[3] = {0, 0, 0};
};
struct Tri {
    uint32_t v[3] = {0, 0, 0};
    int material = -1;
    int part = 0;
    float fn[3] = {0, 0, 1};
};
struct Material {
    std::string name;
    float color[4] = {1, 1, 1, 1};
    std::string texture;
    std::shared_ptr<const game::Surface> tex;
};
struct Model {
    std::vector<Vertex> verts;
    std::vector<Tri> tris;
    std::vector<Material> mats;
    std::vector<std::string> parts;
    std::vector<std::string> missing;
    bool normals = false;
    double center[3] = {0, 0, 0}, radius = 1, lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
    std::string error;
};

std::string folderOf(const std::string& path) {
    const size_t at = path.find_last_of('/');
    return at == std::string::npos ? "" : path.substr(0, at + 1);
}

// A path within the game: a file's folder joined to a name in it, its "." and ".." taken away.
std::string joined(const std::string& folder, std::string name) {
    std::replace(name.begin(), name.end(), '\\', '/');
    std::vector<std::string> parts;
    std::stringstream in(folder + name);
    std::string piece;
    while (std::getline(in, piece, '/')) {
        if (piece.empty() || piece == ".") continue;
        if (piece == "..") {
            if (!parts.empty()) parts.pop_back();
            continue;
        }
        parts.push_back(piece);
    }
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) out += (i ? "/" : "") + parts[i];
    return out;
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::shared_ptr<const game::Surface> pngFrom(const Bytes& bytes) {
    try {
        return std::make_shared<game::Surface>(game::toSurface(decodePngFile(bytes), false));
    } catch (...) {
        return nullptr;
    }
}

void finish(Model& m) {
    if (m.verts.empty() || m.tris.empty()) {
        if (m.error.empty()) m.error = "it holds no triangles";
        return;
    }
    for (int k = 0; k < 3; ++k) m.lo[k] = 1e300, m.hi[k] = -1e300;
    for (const Vertex& v : m.verts)
        for (int k = 0; k < 3; ++k) m.lo[k] = std::min(m.lo[k], double(v.p[k])), m.hi[k] = std::max(m.hi[k], double(v.p[k]));
    double r2 = 0;
    for (int k = 0; k < 3; ++k) m.center[k] = (m.lo[k] + m.hi[k]) / 2;
    for (const Vertex& v : m.verts) {
        double d = 0;
        for (int k = 0; k < 3; ++k) d += (v.p[k] - m.center[k]) * (v.p[k] - m.center[k]);
        r2 = std::max(r2, d);
    }
    m.radius = r2 > 0 ? std::sqrt(r2) : 1;
    for (Tri& t : m.tris) {
        const float* a = m.verts[t.v[0]].p;
        const float* b = m.verts[t.v[1]].p;
        const float* c = m.verts[t.v[2]].p;
        const double u[3] = {double(b[0]) - a[0], double(b[1]) - a[1], double(b[2]) - a[2]};
        const double w[3] = {double(c[0]) - a[0], double(c[1]) - a[1], double(c[2]) - a[2]};
        double n[3] = {u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]};
        const double len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (len > 0)
            for (int k = 0; k < 3; ++k) t.fn[k] = float(n[k] / len);
    }
}

int partNamed(Model& m, const std::string& name) {
    for (size_t i = 0; i < m.parts.size(); ++i)
        if (m.parts[i] == name) return int(i);
    m.parts.push_back(name);
    return int(m.parts.size() - 1);
}

// ── OBJ and MTL ──────────────────────────────────────────────────────────────
void readMtl(NeoGame* g, Model& m, const std::string& path, std::map<std::string, int>& byName) {
    auto bytes = g->readFile(path);
    if (!bytes) {
        m.missing.push_back(path);
        return;
    }
    const std::string folder = folderOf(path);
    std::stringstream in(std::string(bytes->begin(), bytes->end()));
    std::string line;
    int at = -1;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::stringstream ls(line);
        std::string word;
        ls >> word;
        if (word == "newmtl") {
            std::string name;
            std::getline(ls >> std::ws, name);
            Material mat;
            mat.name = name;
            m.mats.push_back(mat);
            at = int(m.mats.size() - 1);
            byName[name] = at;
        } else if (at < 0) {
            continue;
        } else if (word == "Kd") {
            ls >> m.mats[at].color[0] >> m.mats[at].color[1] >> m.mats[at].color[2];
        } else if (word == "d") {
            ls >> m.mats[at].color[3];
        } else if (word == "Tr") {
            float tr = 0;
            ls >> tr;
            m.mats[at].color[3] = 1 - tr;
        } else if (word == "map_Kd") {
            // (Its options first, the file's name last.)
            std::string rest, last;
            while (ls >> rest) last = rest;
            if (!last.empty()) m.mats[at].texture = joined(folder, last);
        }
    }
}

void readObj(NeoGame* g, Model& m, const std::string& path, const Bytes& bytes) {
    const std::string folder = folderOf(path);
    std::vector<std::array<float, 3>> pos, nor;
    std::vector<std::array<float, 2>> tex;
    std::map<std::array<int, 3>, uint32_t> made;
    std::map<std::string, int> mats;
    int material = -1, part = -1;
    std::string text(bytes.begin(), bytes.end());
    size_t at = 0;
    std::vector<int> corners;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos || line[first] == '#') continue;
        const char* s = line.c_str() + first;
        auto next = [&](const char*& p) {
            char* e;
            const float v = std::strtof(p, &e);
            p = e;
            return v;
        };
        if (s[0] == 'v' && (s[1] == ' ' || s[1] == '\t')) {
            const char* p = s + 2;
            std::array<float, 3> v{};
            v[0] = next(p), v[1] = next(p), v[2] = next(p);
            pos.push_back(v);
        } else if (s[0] == 'v' && s[1] == 't') {
            const char* p = s + 2;
            std::array<float, 2> v{};
            v[0] = next(p), v[1] = next(p);
            tex.push_back(v);
        } else if (s[0] == 'v' && s[1] == 'n') {
            const char* p = s + 2;
            std::array<float, 3> v{};
            v[0] = next(p), v[1] = next(p), v[2] = next(p);
            nor.push_back(v);
        } else if (s[0] == 'f' && (s[1] == ' ' || s[1] == '\t')) {
            std::stringstream ls(s + 2);
            std::string corner;
            corners.clear();
            while (ls >> corner) {
                int idx[3] = {0, 0, 0};
                int k = 0;
                size_t from = 0;
                while (k < 3 && from <= corner.size()) {
                    const size_t slash = corner.find('/', from);
                    const std::string piece = corner.substr(from, slash == std::string::npos ? std::string::npos : slash - from);
                    idx[k] = piece.empty() ? 0 : std::atoi(piece.c_str());
                    ++k;
                    if (slash == std::string::npos) break;
                    from = slash + 1;
                }
                const int counts[3] = {int(pos.size()), int(tex.size()), int(nor.size())};
                for (int c = 0; c < 3; ++c) {
                    if (idx[c] < 0) idx[c] = counts[c] + idx[c] + 1;
                    if (idx[c] < 0 || idx[c] > counts[c]) idx[c] = 0;
                }
                if (idx[0] == 0) continue;
                const std::array<int, 3> key{idx[0], idx[1], idx[2]};
                auto found = made.find(key);
                if (found == made.end()) {
                    Vertex v;
                    for (int c = 0; c < 3; ++c) v.p[c] = pos[idx[0] - 1][c];
                    if (idx[1]) v.t[0] = tex[idx[1] - 1][0], v.t[1] = 1 - tex[idx[1] - 1][1];
                    if (idx[2]) {
                        for (int c = 0; c < 3; ++c) v.n[c] = nor[idx[2] - 1][c];
                        m.normals = true;
                    }
                    m.verts.push_back(v);
                    found = made.emplace(key, uint32_t(m.verts.size() - 1)).first;
                }
                corners.push_back(int(found->second));
            }
            if (part < 0) part = partNamed(m, "model");
            for (size_t k = 1; k + 1 < corners.size(); ++k) {
                Tri t;
                t.v[0] = uint32_t(corners[0]), t.v[1] = uint32_t(corners[k]), t.v[2] = uint32_t(corners[k + 1]);
                t.material = material, t.part = part;
                m.tris.push_back(t);
            }
        } else if ((s[0] == 'o' || s[0] == 'g') && (s[1] == ' ' || s[1] == '\t')) {
            std::string name = s + 2;
            name.erase(0, name.find_first_not_of(" \t"));
            while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) name.pop_back();
            if (!name.empty()) part = partNamed(m, name);
        } else if (std::strncmp(s, "usemtl", 6) == 0) {
            std::string name = s + 6;
            name.erase(0, name.find_first_not_of(" \t"));
            const auto found = mats.find(name);
            if (found != mats.end()) {
                material = found->second;
            } else {
                Material mat;
                mat.name = name;
                m.mats.push_back(mat);
                material = int(m.mats.size() - 1);
                mats[name] = material;
            }
        } else if (std::strncmp(s, "mtllib", 6) == 0) {
            std::stringstream ls(s + 6);
            std::string file;
            while (ls >> file) readMtl(g, m, joined(folder, file), mats);
        }
    }
}

// ── glTF 2.0 ─────────────────────────────────────────────────────────────────
int b64(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}

Bytes base64(const std::string& s, size_t from) {
    Bytes out;
    uint32_t acc = 0;
    int bits = 0;
    for (size_t i = from; i < s.size(); ++i) {
        const int v = b64(s[i]);
        if (v < 0) continue;
        acc = (acc << 6) | uint32_t(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(uint8_t((acc >> bits) & 0xFF));
        }
    }
    return out;
}

struct Gltf {
    const Json* doc = nullptr;
    std::vector<Bytes> buffers;
    std::string folder;
};

std::optional<Bytes> uriBytes(NeoGame* g, const std::string& folder, const std::string& uri) {
    if (uri.rfind("data:", 0) == 0) {
        const size_t comma = uri.find(',');
        if (comma == std::string::npos) return std::nullopt;
        return base64(uri, comma + 1);
    }
    std::string name;
    // (Spaces and other marks may be written %XX.)
    for (size_t i = 0; i < uri.size(); ++i) {
        if (uri[i] == '%' && i + 2 < uri.size()) {
            name.push_back(char(std::strtol(uri.substr(i + 1, 2).c_str(), nullptr, 16)));
            i += 2;
        } else {
            name.push_back(uri[i]);
        }
    }
    return g->readFile(joined(folder, name));
}

const Json& at(const Json& j, size_t i) {
    static const Json null;
    return j.type == Json::Type::Array && i < j.array.size() ? j.array[i] : null;
}

// A bufferView's bytes: its buffer, offset, length and stride.
bool viewOf(const Gltf& gl, int64_t index, const uint8_t*& data, size_t& length, size_t& stride) {
    const Json& v = at((*gl.doc)["bufferViews"], size_t(index));
    if (v.isNull()) return false;
    const int64_t buffer = v["buffer"].integer(-1);
    if (buffer < 0 || size_t(buffer) >= gl.buffers.size()) return false;
    const int64_t byteOffset = v["byteOffset"].integer(0), byteLength = v["byteLength"].integer(0);
    const int64_t byteStride = v["byteStride"].integer(0);
    // (A stride is at most 252, as glTF allows.)
    if (byteOffset < 0 || byteLength < 0 || byteStride < 0 || byteStride > 252) return false;
    const uint64_t have = gl.buffers[size_t(buffer)].size();
    if (uint64_t(byteOffset) > have || uint64_t(byteLength) > have - uint64_t(byteOffset)) return false;
    const size_t offset = size_t(byteOffset);
    length = size_t(byteLength);
    stride = size_t(byteStride);
    data = gl.buffers[size_t(buffer)].data() + offset;
    return true;
}

// An accessor's values as numbers, comps to each (normalized whole numbers made 0 to 1).
bool accessor(const Gltf& gl, int64_t index, int comps, std::vector<float>& out) {
    const Json& a = at((*gl.doc)["accessors"], size_t(index));
    if (a.isNull() || a["bufferView"].isNull()) return false;
    const uint8_t* data;
    size_t length, stride;
    if (!viewOf(gl, a["bufferView"].integer(-1), data, length, stride)) return false;
    const int64_t byteOffset = a["byteOffset"].integer(0), counted = a["count"].integer(0);
    if (byteOffset < 0 || counted <= 0 || uint64_t(byteOffset) > length) return false;
    const size_t offset = size_t(byteOffset);
    const size_t count = size_t(counted);
    const int64_t type = a["componentType"].integer(5126);
    const bool normalized = a["normalized"].type == Json::Type::Bool && a["normalized"].boolean;
    const size_t size = type == 5126 || type == 5125 ? 4 : (type == 5123 || type == 5122 ? 2 : 1);
    const std::string kind = a["type"].str("SCALAR");
    const int have = kind == "VEC2" ? 2 : kind == "VEC3" ? 3 : kind == "VEC4" ? 4 : 1;
    if (stride == 0) stride = size * size_t(have);
    const size_t element = size * size_t(have);
    if (element > length - offset || count - 1 > (length - offset - element) / stride) return false;
    out.assign(count * size_t(comps), 0.0f);
    for (size_t i = 0; i < count; ++i) {
        const uint8_t* p = data + offset + i * stride;
        for (int c = 0; c < std::min(comps, have); ++c) {
            const uint8_t* q = p + size_t(c) * size;
            float v = 0;
            if (type == 5126) {
                std::memcpy(&v, q, 4);
            } else if (type == 5125) {
                uint32_t u;
                std::memcpy(&u, q, 4);
                v = float(u);
            } else if (type == 5123) {
                uint16_t u;
                std::memcpy(&u, q, 2);
                v = normalized ? u / 65535.0f : float(u);
            } else if (type == 5122) {
                int16_t u;
                std::memcpy(&u, q, 2);
                v = normalized ? std::max(-1.0f, u / 32767.0f) : float(u);
            } else if (type == 5121) {
                v = normalized ? *q / 255.0f : float(*q);
            } else if (type == 5120) {
                const int8_t u = int8_t(*q);
                v = normalized ? std::max(-1.0f, u / 127.0f) : float(u);
            }
            out[i * size_t(comps) + size_t(c)] = v;
        }
    }
    return true;
}

void identity(double m[16]) {
    for (int i = 0; i < 16; ++i) m[i] = (i % 5 == 0) ? 1 : 0;
}
// a = a * b, both column-major.
void multiply(double a[16], const double b[16]) {
    double r[16];
    for (int c = 0; c < 4; ++c)
        for (int rr = 0; rr < 4; ++rr) {
            double s = 0;
            for (int k = 0; k < 4; ++k) s += a[k * 4 + rr] * b[c * 4 + k];
            r[c * 4 + rr] = s;
        }
    std::copy(r, r + 16, a);
}

double num(const Json& j, size_t i, double fallback) {
    const Json& v = at(j, i);
    return v.type == Json::Type::Number ? v.number : fallback;
}

void nodeMatrix(const Json& node, double m[16]) {
    identity(m);
    const Json& mat = node["matrix"];
    if (mat.type == Json::Type::Array && mat.array.size() == 16) {
        for (int i = 0; i < 16; ++i) m[i] = mat.array[size_t(i)].number;
        return;
    }
    const Json& t = node["translation"];
    const Json& r = node["rotation"];
    const Json& s = node["scale"];
    const double tx = num(t, 0, 0), ty = num(t, 1, 0), tz = num(t, 2, 0);
    const double qx = num(r, 0, 0), qy = num(r, 1, 0), qz = num(r, 2, 0), qw = num(r, 3, 1);
    const double sx = num(s, 0, 1), sy = num(s, 1, 1), sz = num(s, 2, 1);
    const double rot[9] = {1 - 2 * (qy * qy + qz * qz), 2 * (qx * qy + qz * qw), 2 * (qx * qz - qy * qw),
                           2 * (qx * qy - qz * qw), 1 - 2 * (qx * qx + qz * qz), 2 * (qy * qz + qx * qw),
                           2 * (qx * qz + qy * qw), 2 * (qy * qz - qx * qw), 1 - 2 * (qx * qx + qy * qy)};
    // (Columns: the rotation's, each scaled; then the translation.)
    for (int c = 0; c < 3; ++c) {
        const double k = c == 0 ? sx : (c == 1 ? sy : sz);
        for (int rr = 0; rr < 3; ++rr) m[c * 4 + rr] = rot[c * 3 + rr] * k;
    }
    m[12] = tx, m[13] = ty, m[14] = tz;
}

int gltfMaterial(NeoGame* g, Model& m, const Gltf& gl, int64_t index, std::map<int64_t, int>& done) {
    if (index < 0) return -1;
    const auto found = done.find(index);
    if (found != done.end()) return found->second;
    const Json& mat = at((*gl.doc)["materials"], size_t(index));
    Material out;
    out.name = mat["name"].str("material " + std::to_string(index));
    const Json& pbr = mat["pbrMetallicRoughness"];
    const Json& factor = pbr["baseColorFactor"];
    for (int k = 0; k < 4; ++k) out.color[k] = float(num(factor, size_t(k), 1));
    const Json& texture = pbr["baseColorTexture"];
    if (!texture.isNull()) {
        const Json& tx = at((*gl.doc)["textures"], size_t(texture["index"].integer(-1)));
        const int64_t source = tx["source"].integer(-1);
        const Json& image = at((*gl.doc)["images"], size_t(source));
        if (!image.isNull()) {
            const std::string uri = image["uri"].str();
            std::optional<Bytes> bytes;
            std::string what;
            if (!uri.empty()) {
                what = uri.rfind("data:", 0) == 0 ? "image " + std::to_string(source) : joined(gl.folder, uri);
                bytes = uriBytes(g, gl.folder, uri);
            } else if (!image["bufferView"].isNull()) {
                what = "image " + std::to_string(source);
                const uint8_t* data;
                size_t length, stride;
                if (viewOf(gl, image["bufferView"].integer(-1), data, length, stride)) bytes = Bytes(data, data + length);
            }
            out.texture = what;
            if (bytes) out.tex = pngFrom(*bytes);
            if (!out.tex) m.missing.push_back(what + (bytes ? " (not a PNG)" : ""));
        }
    }
    m.mats.push_back(out);
    const int i = int(m.mats.size() - 1);
    done[index] = i;
    return i;
}

void gltfNode(NeoGame* g, Model& m, const Gltf& gl, int64_t index, const double parent[16], int depth, std::map<int64_t, int>& mats) {
    const Json& node = at((*gl.doc)["nodes"], size_t(index));
    if (node.isNull() || depth > 64) return;
    double mat[16];
    std::copy(parent, parent + 16, mat);
    double own[16];
    nodeMatrix(node, own);
    multiply(mat, own);
    const int64_t meshIndex = node["mesh"].integer(-1);
    if (meshIndex >= 0) {
        const Json& mesh = at((*gl.doc)["meshes"], size_t(meshIndex));
        std::string name = node["name"].str(mesh["name"].str("mesh " + std::to_string(meshIndex)));
        const int part = partNamed(m, name);
        for (const Json& prim : mesh["primitives"].array) {
            if (prim["mode"].integer(4) != 4) continue;
            const Json& attrs = prim["attributes"];
            std::vector<float> P, N, T, I;
            if (attrs["POSITION"].isNull() || !accessor(gl, attrs["POSITION"].integer(-1), 3, P)) continue;
            const bool hasN = !attrs["NORMAL"].isNull() && accessor(gl, attrs["NORMAL"].integer(-1), 3, N);
            const bool hasT = !attrs["TEXCOORD_0"].isNull() && accessor(gl, attrs["TEXCOORD_0"].integer(-1), 2, T);
            const size_t count = P.size() / 3;
            const uint32_t base = uint32_t(m.verts.size());
            for (size_t i = 0; i < count; ++i) {
                Vertex v;
                const double x = P[i * 3], y = P[i * 3 + 1], z = P[i * 3 + 2];
                for (int r = 0; r < 3; ++r) v.p[r] = float(mat[r] * x + mat[4 + r] * y + mat[8 + r] * z + mat[12 + r]);
                if (hasN && N.size() >= (i + 1) * 3) {
                    const double nx = N[i * 3], ny = N[i * 3 + 1], nz = N[i * 3 + 2];
                    double n[3];
                    for (int r = 0; r < 3; ++r) n[r] = mat[r] * nx + mat[4 + r] * ny + mat[8 + r] * nz;
                    const double len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                    if (len > 0)
                        for (int r = 0; r < 3; ++r) v.n[r] = float(n[r] / len);
                }
                if (hasT && T.size() >= (i + 1) * 2) v.t[0] = T[i * 2], v.t[1] = T[i * 2 + 1];
                m.verts.push_back(v);
            }
            if (hasN) m.normals = true;
            const int material = gltfMaterial(g, m, gl, prim["material"].integer(-1), mats);
            std::vector<uint32_t> idx;
            if (!prim["indices"].isNull() && accessor(gl, prim["indices"].integer(-1), 1, I)) {
                for (float f : I) idx.push_back(uint32_t(f));
            } else {
                for (size_t i = 0; i < count; ++i) idx.push_back(uint32_t(i));
            }
            for (size_t i = 0; i + 2 < idx.size(); i += 3) {
                if (idx[i] >= count || idx[i + 1] >= count || idx[i + 2] >= count) continue;
                Tri t;
                t.v[0] = base + idx[i], t.v[1] = base + idx[i + 1], t.v[2] = base + idx[i + 2];
                t.material = material, t.part = part;
                m.tris.push_back(t);
            }
        }
    }
    for (const Json& child : node["children"].array) gltfNode(g, m, gl, child.integer(-1), mat, depth + 1, mats);
}

void readGltf(NeoGame* g, Model& m, const std::string& path, const Bytes& bytes) {
    std::string text;
    Bytes bin;
    bool glb = bytes.size() >= 12 && std::memcmp(bytes.data(), "glTF", 4) == 0;
    if (glb) {
        size_t atp = 12;
        while (atp + 8 <= bytes.size()) {
            uint32_t len, kind;
            std::memcpy(&len, &bytes[atp], 4);
            std::memcpy(&kind, &bytes[atp + 4], 4);
            if (len > bytes.size() - atp - 8) break;
            if (kind == 0x4E4F534A) text.assign(bytes.begin() + long(atp + 8), bytes.begin() + long(atp + 8 + len));
            else if (kind == 0x004E4942) bin.assign(bytes.begin() + long(atp + 8), bytes.begin() + long(atp + 8 + len));
            atp += 8 + len;
        }
    } else {
        text.assign(bytes.begin(), bytes.end());
    }
    Json doc;
    try {
        doc = Json::parse(text);
    } catch (const std::exception& ex) {
        m.error = std::string("its JSON cannot be read: ") + ex.what();
        return;
    }
    Gltf gl;
    gl.doc = &doc;
    gl.folder = folderOf(path);
    size_t bi = 0;
    for (const Json& b : doc["buffers"].array) {
        const std::string uri = b["uri"].str();
        if (uri.empty() && glb && bi == 0) {
            gl.buffers.push_back(bin);
        } else if (auto data = uriBytes(g, gl.folder, uri)) {
            gl.buffers.push_back(std::move(*data));
        } else {
            m.missing.push_back(joined(gl.folder, uri));
            gl.buffers.emplace_back();
        }
        ++bi;
    }
    double root[16];
    identity(root);
    std::map<int64_t, int> mats;
    const Json& scenes = doc["scenes"];
    const Json& scene = at(scenes, size_t(doc["scene"].integer(0)));
    if (!scene.isNull()) {
        for (const Json& n : scene["nodes"].array) gltfNode(g, m, gl, n.integer(-1), root, 0, mats);
    } else {
        // (No scene: every node that is no other's child.)
        std::vector<bool> child(doc["nodes"].array.size(), false);
        for (const Json& n : doc["nodes"].array)
            for (const Json& c : n["children"].array)
                if (c.integer(-1) >= 0 && size_t(c.integer(-1)) < child.size()) child[size_t(c.integer(-1))] = true;
        for (size_t i = 0; i < child.size(); ++i)
            if (!child[i]) gltfNode(g, m, gl, int64_t(i), root, 0, mats);
    }
}

// ── the models read ──────────────────────────────────────────────────────────
std::map<std::pair<const NeoGame*, std::string>, std::shared_ptr<Model>> models;

std::shared_ptr<Model> modelAt(NeoGame* g, const std::string& path) {
    const auto key = std::make_pair(static_cast<const NeoGame*>(g), path);
    const auto found = models.find(key);
    if (found != models.end()) return found->second;
    auto m = std::make_shared<Model>();
    auto bytes = g->readFile(path);
    if (!bytes) {
        m->error = "there is no such file";
    } else {
        const std::string l = lower(path);
        try {
            if (l.size() > 4 && l.compare(l.size() - 4, 4, ".obj") == 0) readObj(g, *m, path, *bytes);
            else if ((l.size() > 5 && l.compare(l.size() - 5, 5, ".gltf") == 0) || (l.size() > 4 && l.compare(l.size() - 4, 4, ".glb") == 0)) readGltf(g, *m, path, *bytes);
            else m->error = "it is not an OBJ, glTF or GLB file";
        } catch (const std::exception& ex) {
            m->error = ex.what();
        }
        for (Material& mat : m->mats) {
            if (mat.tex || mat.texture.empty() || mat.texture.rfind("image ", 0) == 0) continue;
            mat.tex = g->picture(mat.texture);
            if (!mat.tex) m->missing.push_back(mat.texture);
        }
        finish(*m);
    }
    if (models.size() > 64) models.clear();
    models[key] = m;
    return m;
}

// ── drawing ──────────────────────────────────────────────────────────────────
struct Shot {
    std::string key;
    std::shared_ptr<Model> model;
    int32_t x = 0, y = 0, w = 0, h = 0;
    game::Surface color;
    std::vector<float> depth;    // 1 / distance; 0 where nothing is
    std::vector<int32_t> tri;    // the triangle seen at each point; -1 where none
    double rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    double scale = 1, dist = 4, f = 1, cx = 0, cy = 0, pan[2] = {0, 0};

    // A point of the model in the view's space (x right, y up, z away from the eye).
    void toView(const float p[3], double out[3]) const {
        const double q[3] = {(p[0] - model->center[0]) * scale, (p[1] - model->center[1]) * scale, (p[2] - model->center[2]) * scale};
        double r[3];
        for (int k = 0; k < 3; ++k) r[k] = rot[k * 3] * q[0] + rot[k * 3 + 1] * q[1] + rot[k * 3 + 2] * q[2];
        out[0] = r[0] + pan[0], out[1] = r[1] + pan[1], out[2] = dist - r[2];
    }
    void turnNormal(const float n[3], double out[3]) const {
        double r[3];
        for (int k = 0; k < 3; ++k) r[k] = rot[k * 3] * n[0] + rot[k * 3 + 1] * n[1] + rot[k * 3 + 2] * n[2];
        out[0] = r[0], out[1] = r[1], out[2] = -r[2];
    }
};
std::map<std::string, Shot> shots;

// Rotation: roll about the line of sight, after pitch about the across, after yaw about the model's up.
void rotation(double yaw, double pitch, double roll, double m[9]) {
    const double cy = std::cos(yaw * kDeg), sy = std::sin(yaw * kDeg);
    const double cp = std::cos(pitch * kDeg), sp = std::sin(pitch * kDeg);
    const double cr = std::cos(roll * kDeg), sr = std::sin(roll * kDeg);
    const double Y[9] = {cy, 0, sy, 0, 1, 0, -sy, 0, cy};
    const double X[9] = {1, 0, 0, 0, cp, -sp, 0, sp, cp};
    const double Z[9] = {cr, -sr, 0, sr, cr, 0, 0, 0, 1};
    double XY[9];
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) XY[r * 3 + c] = X[r * 3] * Y[c] + X[r * 3 + 1] * Y[3 + c] + X[r * 3 + 2] * Y[6 + c];
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) m[r * 3 + c] = Z[r * 3] * XY[c] + Z[r * 3 + 1] * XY[3 + c] + Z[r * 3 + 2] * XY[6 + c];
}

struct Corner {
    double x, y, z;     // in the view's space
    double u, v;        // texture point
    double light;       // 0 to 1
};

struct Opts {
    double yaw = 0, pitch = 0, roll = 0, zoom = 1, panX = 0, panY = 0, fov = 30, ambient = 0.38;
    double light[3] = {-0.42, 0.62, -0.66};
    std::vector<bool> hidden;
    std::vector<std::array<uint32_t, 4>> tint;  // by part; alpha 0: none
    uint32_t opacity = 255;
    bool plain = false;  // drawn in one plain color, no texture (a sketch)
    std::string slot;
    std::string key;
};

void readOpts(lua_State* L, int i, const Model& m, Opts& o) {
    o.hidden.assign(m.parts.size(), false);
    o.tint.assign(m.parts.size(), {0, 0, 0, 0});
    if (!lua_istable(L, i)) return;
    o.yaw = fieldNumber(L, i, "yaw", 0), o.pitch = fieldNumber(L, i, "pitch", 0), o.roll = fieldNumber(L, i, "roll", 0);
    o.zoom = std::clamp(fieldNumber(L, i, "zoom", 1), 0.05, 50.0);
    o.panX = fieldNumber(L, i, "pan_x", 0), o.panY = fieldNumber(L, i, "pan_y", 0);
    o.fov = std::clamp(fieldNumber(L, i, "fov", 30), 5.0, 120.0);
    o.ambient = std::clamp(fieldNumber(L, i, "ambient", 0.38), 0.0, 1.0);
    o.opacity = uint32_t(std::clamp(fieldNumber(L, i, "opacity", 255), 0.0, 255.0));
    lua_getfield(L, i, "plain");
    o.plain = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    if (o.plain) o.key += "plain;";
    lua_getfield(L, i, "light");
    if (lua_istable(L, -1)) {
        for (int k = 0; k < 3; ++k) {
            lua_rawgeti(L, -1, k + 1);
            if (lua_isnumber(L, -1)) o.light[k] = lua_tonumber(L, -1);
            lua_pop(L, 1);
        }
        o.light[0] = fieldNumber(L, -1, "x", o.light[0]), o.light[1] = fieldNumber(L, -1, "y", o.light[1]), o.light[2] = fieldNumber(L, -1, "z", o.light[2]);
    }
    lua_pop(L, 1);
    const double len = std::sqrt(o.light[0] * o.light[0] + o.light[1] * o.light[1] + o.light[2] * o.light[2]);
    if (len > 0)
        for (double& c : o.light) c /= len;
    auto partIndex = [&](const std::string& name) {
        for (size_t k = 0; k < m.parts.size(); ++k)
            if (m.parts[k] == name) return int(k);
        return -1;
    };
    lua_getfield(L, i, "hidden");
    if (lua_istable(L, -1)) {
        lua_pushnil(L);
        while (lua_next(L, -2)) {
            std::string name;
            if (lua_type(L, -2) == LUA_TSTRING && lua_toboolean(L, -1)) name = lua_tostring(L, -2);
            else if (lua_type(L, -1) == LUA_TSTRING) name = lua_tostring(L, -1);
            const int k = partIndex(name);
            if (k >= 0) o.hidden[size_t(k)] = true;
            o.key += "h:" + name + ";";
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    lua_getfield(L, i, "tint");
    if (lua_istable(L, -1)) {
        lua_pushnil(L);
        while (lua_next(L, -2)) {
            if (lua_type(L, -2) == LUA_TSTRING && lua_istable(L, -1)) {
                const std::string name = lua_tostring(L, -2);
                std::array<uint32_t, 4> c{0, 0, 0, 160};
                for (int k = 0; k < 4; ++k) {
                    lua_rawgeti(L, -1, k + 1);
                    if (lua_isnumber(L, -1)) c[size_t(k)] = uint32_t(std::clamp(lua_tonumber(L, -1), 0.0, 255.0));
                    lua_pop(L, 1);
                }
                const int k = partIndex(name);
                if (k >= 0) o.tint[size_t(k)] = c;
                o.key += "t:" + name + ":" + std::to_string(c[0]) + "," + std::to_string(c[1]) + "," + std::to_string(c[2]) + "," + std::to_string(c[3]) + ";";
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    lua_getfield(L, i, "slot");
    if (lua_isstring(L, -1)) o.slot = lua_tostring(L, -1);
    lua_pop(L, 1);
    char nums[260];
    std::snprintf(nums, sizeof nums, "%.4f|%.4f|%.4f|%.4f|%.4f|%.4f|%.3f|%.3f|%.3f|%.3f|%.3f|", o.yaw, o.pitch, o.roll, o.zoom, o.panX, o.panY, o.fov,
                  o.ambient, o.light[0], o.light[1], o.light[2]);
    o.key += nums;
}

// One triangle (already in front of the eye) laid into the shot.
void raster(Shot& s, const Corner c[3], const Material* mat, const std::array<uint32_t, 4>& tint, int32_t index) {
    double sx[3], sy[3], iz[3];
    for (int k = 0; k < 3; ++k) {
        iz[k] = 1.0 / c[k].z;
        sx[k] = s.cx + s.f * c[k].x * iz[k] - s.x;
        sy[k] = s.cy - s.f * c[k].y * iz[k] - s.y;
    }
    const double area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
    if (std::fabs(area) < 1e-9) return;
    const int32_t x0 = std::max(0, int32_t(std::floor(std::min({sx[0], sx[1], sx[2]})))),
                  x1 = std::min(s.w - 1, int32_t(std::ceil(std::max({sx[0], sx[1], sx[2]})))),
                  y0 = std::max(0, int32_t(std::floor(std::min({sy[0], sy[1], sy[2]})))),
                  y1 = std::min(s.h - 1, int32_t(std::ceil(std::max({sy[0], sy[1], sy[2]}))));
    if (x0 > x1 || y0 > y1) return;
    const double inv = 1.0 / area;
    const double uz[3] = {c[0].u * iz[0], c[1].u * iz[1], c[2].u * iz[2]}, vz[3] = {c[0].v * iz[0], c[1].v * iz[1], c[2].v * iz[2]};
    const game::Surface* tex = mat && mat->tex ? mat->tex.get() : nullptr;
    const double base[4] = {mat ? mat->color[0] : 0.8, mat ? mat->color[1] : 0.8, mat ? mat->color[2] : 0.8, mat ? mat->color[3] : 1.0};
    for (int32_t y = y0; y <= y1; ++y) {
        const double py = y + 0.5;
        for (int32_t x = x0; x <= x1; ++x) {
            const double px = x + 0.5;
            double w0 = ((sx[1] - px) * (sy[2] - py) - (sx[2] - px) * (sy[1] - py)) * inv;
            double w1 = ((sx[2] - px) * (sy[0] - py) - (sx[0] - px) * (sy[2] - py)) * inv;
            double w2 = 1 - w0 - w1;
            if (w0 < -1e-9 || w1 < -1e-9 || w2 < -1e-9) continue;
            const double z = w0 * iz[0] + w1 * iz[1] + w2 * iz[2];
            const size_t at = size_t(y) * s.w + x;
            if (z <= s.depth[at]) continue;
            double r = base[0], g = base[1], b = base[2], a = base[3];
            if (tex) {
                double u = (w0 * uz[0] + w1 * uz[1] + w2 * uz[2]) / z, v = (w0 * vz[0] + w1 * vz[1] + w2 * vz[2]) / z;
                u -= std::floor(u), v -= std::floor(v);
                const uint32_t t = samplePoint(*tex, u * tex->width, v * tex->height, true);
                r *= (t & 0xFF) / 255.0, g *= ((t >> 8) & 0xFF) / 255.0, b *= ((t >> 16) & 0xFF) / 255.0, a *= (t >> 24) / 255.0;
            }
            if (a < 0.5) continue;
            const double light = w0 * c[0].light + w1 * c[1].light + w2 * c[2].light;
            r *= light, g *= light, b *= light;
            if (tint[3]) {
                const double k = tint[3] / 255.0;
                r = r * (1 - k) + tint[0] / 255.0 * k, g = g * (1 - k) + tint[1] / 255.0 * k, b = b * (1 - k) + tint[2] / 255.0 * k;
            }
            s.depth[at] = float(z);
            s.tri[at] = index;
            s.color.pixels[at] = game::rgb(uint32_t(std::clamp(r, 0.0, 1.0) * 255 + 0.5), uint32_t(std::clamp(g, 0.0, 1.0) * 255 + 0.5),
                                           uint32_t(std::clamp(b, 0.0, 1.0) * 255 + 0.5));
        }
    }
}

constexpr double kNear = 0.02;

void render(Shot& s, const Opts& o) {
    const Model& m = *s.model;
    s.color.resize(s.w, s.h, 0);
    std::fill(s.color.pixels.begin(), s.color.pixels.end(), 0u);
    s.depth.assign(size_t(s.w) * s.h, 0.0f);
    s.tri.assign(size_t(s.w) * s.h, -1);
    rotation(o.yaw, o.pitch, o.roll, s.rot);
    s.scale = 1 / m.radius;
    const double half = o.fov * kDeg / 2;
    s.dist = std::max(1.05, 1.08 / std::sin(half) / o.zoom);
    s.f = (std::min(s.w, s.h) / 2.0) / std::tan(half);
    s.cx = s.x + s.w / 2.0, s.cy = s.y + s.h / 2.0;
    s.pan[0] = o.panX, s.pan[1] = o.panY;
    std::vector<Corner> at(m.verts.size());
    std::vector<double> vn(m.verts.size() * 3);
    for (size_t i = 0; i < m.verts.size(); ++i) {
        double p[3];
        s.toView(m.verts[i].p, p);
        at[i] = {p[0], p[1], p[2], m.verts[i].t[0], m.verts[i].t[1], 1};
        double n[3];
        s.turnNormal(m.verts[i].n, n);
        vn[i * 3] = n[0], vn[i * 3 + 1] = n[1], vn[i * 3 + 2] = n[2];
    }
    for (size_t ti = 0; ti < m.tris.size(); ++ti) {
        const Tri& t = m.tris[ti];
        if (o.hidden[size_t(t.part)]) continue;
        double fn[3];
        s.turnNormal(t.fn, fn);
        Corner c[3];
        for (int k = 0; k < 3; ++k) {
            c[k] = at[t.v[k]];
            const double* n = m.normals && (vn[t.v[k] * 3] != 0 || vn[t.v[k] * 3 + 1] != 0 || vn[t.v[k] * 3 + 2] != 0) ? &vn[t.v[k] * 3] : fn;
            // (Both sides lit alike: a normal turned away from the eye is turned to face it.)
            double nx = n[0], ny = n[1], nz = n[2];
            if (nx * -c[k].x + ny * -c[k].y + nz * -c[k].z < 0) nx = -nx, ny = -ny, nz = -nz;
            const double d = std::max(0.0, nx * o.light[0] + ny * o.light[1] + nz * o.light[2]);
            c[k].light = o.ambient + (1 - o.ambient) * d;
        }
        const Material* mat = !o.plain && t.material >= 0 && size_t(t.material) < m.mats.size() ? &m.mats[size_t(t.material)] : nullptr;
        const auto& tint = o.tint[size_t(t.part)];
        // (Cut at the near plane: the corners in front kept, and the points where the edges cross it.)
        int front = 0;
        for (const Corner& k : c) front += k.z > kNear;
        if (front == 3) {
            raster(s, c, mat, tint, int32_t(ti));
            continue;
        }
        if (front == 0) continue;
        std::vector<Corner> poly;
        for (int k = 0; k < 3; ++k) {
            const Corner& a = c[k];
            const Corner& b = c[(k + 1) % 3];
            if (a.z > kNear) poly.push_back(a);
            if ((a.z > kNear) != (b.z > kNear)) {
                const double u = (kNear - a.z) / (b.z - a.z);
                poly.push_back({a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u, kNear, a.u + (b.u - a.u) * u, a.v + (b.v - a.v) * u,
                                a.light + (b.light - a.light) * u});
            }
        }
        for (size_t k = 1; k + 1 < poly.size(); ++k) {
            const Corner tri3[3] = {poly[0], poly[k], poly[k + 1]};
            raster(s, tri3, mat, tint, int32_t(ti));
        }
    }
}

std::string pathArg(lua_State* L, int i) { return luaL_checkstring(L, i); }

void pushStrings(lua_State* L, const std::vector<std::string>& list) {
    lua_newtable(L);
    for (size_t i = 0; i < list.size(); ++i) {
        lua_pushlstring(L, list[i].data(), list[i].size());
        lua_rawseti(L, -2, int(i + 1));
    }
}

// host.model_info(path)
int hInfo(lua_State* L) {
    auto m = modelAt(gameOf(L), pathArg(L, 1));
    if (!m->error.empty()) {
        lua_pushnil(L);
        lua_pushstring(L, m->error.c_str());
        return 2;
    }
    lua_newtable(L);
    lua_pushinteger(L, lua_Integer(m->tris.size()));
    lua_setfield(L, -2, "triangles");
    lua_pushinteger(L, lua_Integer(m->verts.size()));
    lua_setfield(L, -2, "vertices");
    pushStrings(L, m->parts);
    lua_setfield(L, -2, "parts");
    std::vector<std::string> mats;
    for (const Material& mat : m->mats) mats.push_back(mat.name);
    pushStrings(L, mats);
    lua_setfield(L, -2, "materials");
    pushStrings(L, m->missing);
    lua_setfield(L, -2, "missing");
    lua_newtable(L);
    for (int k = 0; k < 3; ++k) {
        lua_pushnumber(L, m->hi[k] - m->lo[k]);
        lua_rawseti(L, -2, k + 1);
    }
    lua_setfield(L, -2, "size");
    lua_newtable(L);
    for (int k = 0; k < 3; ++k) {
        lua_pushnumber(L, m->center[k]);
        lua_rawseti(L, -2, k + 1);
    }
    lua_setfield(L, -2, "center");
    lua_pushnumber(L, m->radius);
    lua_setfield(L, -2, "radius");
    return 1;
}

// host.model_draw(path, x, y, w, h[, opts])
int hDraw(lua_State* L) {
    NeoGame* g = gameOf(L);
    const std::string path = pathArg(L, 1);
    auto m = modelAt(g, path);
    const int32_t x = int32_t(std::floor(luaL_checknumber(L, 2))), y = int32_t(std::floor(luaL_checknumber(L, 3)));
    const int32_t w = int32_t(std::ceil(luaL_checknumber(L, 4))), h = int32_t(std::ceil(luaL_checknumber(L, 5)));
    if (!m->error.empty() || w < 1 || h < 1 || w > 8192 || h > 8192) {
        lua_pushboolean(L, 0);
        return 1;
    }
    Opts o;
    readOpts(L, 6, *m, o);
    const std::string slot = o.slot.empty() ? path : o.slot;
    if (shots.size() > 16 && shots.find(slot) == shots.end()) shots.clear();
    Shot& s = shots[slot];
    char where[96];
    std::snprintf(where, sizeof where, "%d,%d,%d,%d|%p|", x, y, w, h, static_cast<const void*>(m.get()));
    const std::string key = where + path + "|" + o.key;
    if (s.key != key) {
        s.model = m;
        s.x = x, s.y = y, s.w = w, s.h = h;
        render(s, o);
        s.key = key;
    }
    game::Surface& canvas = g->canvas();
    const game::Rect area = game::Rect{x, y, x + w, y + h}.clipped(g->clip()).clipped(canvas.bounds());
    for (int32_t py = area.top; py < area.bottom; ++py) {
        const uint32_t* from = &s.color.pixels[size_t(py - y) * w];
        for (int32_t px = area.left; px < area.right; ++px) {
            const uint32_t c = from[px - x];
            const uint32_t a = (c >> 24) * o.opacity / 255;
            if (a) layPoint(canvas, px, py, c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF, a);
        }
    }
    lua_pushboolean(L, 1);
    return 1;
}

// host.model_pick(slot, x, y)
int hPick(lua_State* L) {
    const auto found = shots.find(pathArg(L, 1));
    if (found == shots.end() || !found->second.model) return 0;
    const Shot& s = found->second;
    const int32_t px = int32_t(std::floor(luaL_checknumber(L, 2))) - s.x, py = int32_t(std::floor(luaL_checknumber(L, 3))) - s.y;
    if (px < 0 || py < 0 || px >= s.w || py >= s.h) return 0;
    const int32_t ti = s.tri[size_t(py) * s.w + px];
    if (ti < 0) return 0;
    const Model& m = *s.model;
    const Tri& t = m.tris[size_t(ti)];
    // (The point: where the line of sight through the point's middle meets the triangle.)
    double a[3], b[3], c[3];
    s.toView(m.verts[t.v[0]].p, a);
    s.toView(m.verts[t.v[1]].p, b);
    s.toView(m.verts[t.v[2]].p, c);
    const double dir[3] = {(s.x + px + 0.5 - s.cx) / s.f, (s.cy - (s.y + py + 0.5)) / s.f, 1};
    const double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    const double pv[3] = {dir[1] * e2[2] - dir[2] * e2[1], dir[2] * e2[0] - dir[0] * e2[2], dir[0] * e2[1] - dir[1] * e2[0]};
    const double det = e1[0] * pv[0] + e1[1] * pv[1] + e1[2] * pv[2];
    double u = 1.0 / 3, v = 1.0 / 3;
    if (std::fabs(det) > 1e-12) {
        const double tv[3] = {-a[0], -a[1], -a[2]};
        u = (tv[0] * pv[0] + tv[1] * pv[1] + tv[2] * pv[2]) / det;
        const double qv[3] = {tv[1] * e1[2] - tv[2] * e1[1], tv[2] * e1[0] - tv[0] * e1[2], tv[0] * e1[1] - tv[1] * e1[0]};
        v = (dir[0] * qv[0] + dir[1] * qv[1] + dir[2] * qv[2]) / det;
        u = std::clamp(u, 0.0, 1.0), v = std::clamp(v, 0.0, 1.0 - u);
    }
    const float* A = m.verts[t.v[0]].p;
    const float* B = m.verts[t.v[1]].p;
    const float* C = m.verts[t.v[2]].p;
    lua_pushstring(L, m.parts[size_t(t.part)].c_str());
    for (int k = 0; k < 3; ++k) lua_pushnumber(L, A[k] + (B[k] - A[k]) * u + (C[k] - A[k]) * v);
    for (int k = 0; k < 3; ++k) lua_pushnumber(L, t.fn[k]);
    if (t.material >= 0) lua_pushstring(L, m.mats[size_t(t.material)].name.c_str());
    else lua_pushnil(L);
    return 8;
}

// host.model_project(slot, x, y, z)
int hProject(lua_State* L) {
    const auto found = shots.find(pathArg(L, 1));
    if (found == shots.end() || !found->second.model) return 0;
    const Shot& s = found->second;
    const float p[3] = {float(luaL_checknumber(L, 2)), float(luaL_checknumber(L, 3)), float(luaL_checknumber(L, 4))};
    double v[3];
    s.toView(p, v);
    if (v[2] <= kNear) return 0;
    const double sx = s.cx + s.f * v[0] / v[2], sy = s.cy - s.f * v[1] / v[2];
    lua_pushnumber(L, sx);
    lua_pushnumber(L, sy);
    const int32_t ix = int32_t(std::floor(sx)) - s.x, iy = int32_t(std::floor(sy)) - s.y;
    bool seen = false;
    if (ix >= 0 && iy >= 0 && ix < s.w && iy < s.h) {
        const float d = s.depth[size_t(iy) * s.w + ix];
        // (Seen when nothing there is nearer than the point, give or take a hundredth of the model's size.)
        seen = d > 0 && 1.0 / d >= v[2] - 0.04;
    }
    lua_pushboolean(L, seen);
    return 3;
}

// host.model_seen(slot): each part seen in the picture drawn last: { part = { x, y, w, h, px, py, count } }, its box
// on the screen, the point of it seen nearest its points' middle, and how many points show it
int hSeen(lua_State* L) {
    const auto found = shots.find(pathArg(L, 1));
    if (found == shots.end() || !found->second.model) return 0;
    const Shot& s = found->second;
    const Model& m = *s.model;
    struct Seen {
        int32_t l = 1 << 30, t = 1 << 30, r = -1, b = -1;
        double sx = 0, sy = 0;
        int64_t n = 0;
    };
    std::vector<Seen> seen(m.parts.size());
    for (int32_t y = 0; y < s.h; ++y)
        for (int32_t x = 0; x < s.w; ++x) {
            const int32_t ti = s.tri[size_t(y) * s.w + x];
            if (ti < 0) continue;
            Seen& e = seen[size_t(m.tris[size_t(ti)].part)];
            e.l = std::min(e.l, x), e.r = std::max(e.r, x), e.t = std::min(e.t, y), e.b = std::max(e.b, y);
            e.sx += x, e.sy += y, ++e.n;
        }
    lua_newtable(L);
    for (size_t k = 0; k < seen.size(); ++k) {
        Seen& e = seen[k];
        if (e.n == 0) continue;
        const double mx = e.sx / double(e.n), my = e.sy / double(e.n);
        // (The point of the part nearest its middle, so that a click there finds it.)
        double best = 1e300;
        int32_t bx = e.l, by = e.t;
        for (int32_t y = e.t; y <= e.b; ++y)
            for (int32_t x = e.l; x <= e.r; ++x) {
                const int32_t ti = s.tri[size_t(y) * s.w + x];
                if (ti < 0 || size_t(m.tris[size_t(ti)].part) != k) continue;
                const double d = (x - mx) * (x - mx) + (y - my) * (y - my);
                if (d < best) best = d, bx = x, by = y;
            }
        lua_newtable(L);
        const double vals[7] = {double(e.l + s.x), double(e.t + s.y), double(e.r - e.l + 1), double(e.b - e.t + 1), bx + s.x + 0.5, by + s.y + 0.5, double(e.n)};
        const char* names[7] = {"x", "y", "w", "h", "px", "py", "count"};
        for (int i = 0; i < 7; ++i) {
            lua_pushnumber(L, vals[i]);
            lua_setfield(L, -2, names[i]);
        }
        lua_setfield(L, -2, m.parts[k].c_str());
    }
    return 1;
}

}  // namespace

void openModels(lua_State* L) {
    static const luaL_Reg kModels[] = {{"model_info", hInfo}, {"model_draw", hDraw}, {"model_pick", hPick}, {"model_project", hProject},
                                       {"model_seen", hSeen}, {nullptr, nullptr}};
    luaL_register(L, nullptr, kModels);
}

}  // namespace krol::neo
