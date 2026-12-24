// Part of the Krolmeister Project (2019-2026).

#include "lua_snapshot.h"

#ifdef KROL_TEST_TOOLS

#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "../testaids/byte_io.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lfunc.h"
#include "lgc.h"
#include "lmem.h"
#include "lobject.h"
#include "lstate.h"
#include "lstring.h"
#include "ltable.h"
}

namespace krol::lua {

namespace {

using testaids::ByteReader;
using testaids::ByteWriter;

constexpr uint32_t kMagic = 0x41554C4Bu;  // "KLUA"
constexpr uint32_t kVersion = 1;

// How a value is written: its kind, then what it needs.
enum : uint8_t { kNil, kFalse, kTrue, kNumber, kSelf, kObject, kDeadKey };
// The kinds of object.
enum : uint8_t { kString, kTableExact, kTableRefilled, kLuaFunction, kCFunction, kProto, kUpvalue, kUserdata, kMainThread, kStdFile };

// A C function, by where it lies in the program from one of the interpreter's own: the same in every run of the program.
intptr_t functionPlace(lua_CFunction f) {
    return reinterpret_cast<intptr_t>(reinterpret_cast<const void*>(f)) - reinterpret_cast<intptr_t>(reinterpret_cast<const void*>(&lua_pushnil));
}
lua_CFunction functionAt(intptr_t place) {
    return reinterpret_cast<lua_CFunction>(reinterpret_cast<intptr_t>(reinterpret_cast<const void*>(&lua_pushnil)) + place);
}

// The node every table without a hash part shares, as an interpreter of its own has it (nothing is made in the one kept).
const Node* sharedEmptyNode() {
    static const Node* node = [] {
        lua_State* scratch = luaL_newstate();
        lua_newtable(scratch);
        const Node* n = hvalue(scratch->top - 1)->node;
        lua_close(scratch);
        return n;
    }();
    return node;
}

bool pointerKey(int type) {
    return type == LUA_TTABLE || type == LUA_TFUNCTION || type == LUA_TUSERDATA || type == LUA_TTHREAD || type == LUA_TLIGHTUSERDATA;
}

int stdFile(const Udata* u) {
    if (u->uv.len != sizeof(FILE*)) return -1;
    FILE* f = nullptr;
    std::memcpy(&f, u + 1, sizeof f);
    if (f == stdin) return 0;
    if (f == stdout) return 1;
    if (f == stderr) return 2;
    return -1;
}

class Keeper {
public:
    Keeper(lua_State* L, const void* self) : L_(L), self_(self) {}

    bool keep(Bytes& out, std::string& why) {
        global_State* g = G(L_);
        if (L_->ci != L_->base_ci || L_->top != L_->base || L_->openupval != nullptr) {
            why = "the interpreter is in the middle of a call";
            return false;
        }
        roots_.push_back(registry(L_));
        roots_.push_back(gt(L_));
        for (int i = 0; i < NUM_TAGS; ++i) {
            if (g->mt[i]) reach(obj2gco(g->mt[i]));
        }
        for (const TValue* v : roots_) value(v);
        while (!work_.empty() && why_.empty()) {
            GCObject* o = work_.back();
            work_.pop_back();
            walk(o);
        }
        if (!why_.empty()) {
            why = why_;
            return false;
        }
        ByteWriter w;
        w.u32(kMagic);
        w.u32(kVersion);
        w.u32(uint32_t(order_.size()));
        for (GCObject* o : order_) shell(w, o);
        for (GCObject* o : order_) body(w, o);
        put(w, registry(L_));
        put(w, gt(L_));
        for (int i = 0; i < NUM_TAGS; ++i) w.u32(g->mt[i] ? ids_.at(obj2gco(g->mt[i])) : 0);
        w.u32(uint32_t(g->gcpause));
        w.u32(uint32_t(g->gcstepmul));
        out = std::move(w.out);
        return true;
    }

private:
    void reach(GCObject* o) {
        if (!o || ids_.count(o)) return;
        ids_[o] = uint32_t(order_.size() + 1);
        order_.push_back(o);
        work_.push_back(o);
    }
    void value(const TValue* v) {
        if (ttislightuserdata(v)) {
            if (pvalue(v) != self_ && why_.empty()) why_ = "a light userdata other than the game";
            return;
        }
        if (iscollectable(v) && ttype(v) != LUA_TDEADKEY) reach(gcvalue(v));
    }
    void walk(GCObject* o) {
        switch (o->gch.tt) {
            case LUA_TSTRING: break;
            case LUA_TTABLE: {
                Table* t = gco2h(o);
                if (t->metatable) reach(obj2gco(t->metatable));
                for (int i = 0; i < t->sizearray; ++i) value(&t->array[i]);
                if (t->node != sharedEmptyNode()) {
                    for (int i = 0; i < sizenode(t); ++i) {
                        Node* n = gnode(t, i);
                        if (ttisnil(gval(n))) {
                            // (A key with no value: kept only as a string, number or truth value; see body.)
                            if (ttisstring(key2tval(n))) value(key2tval(n));
                            continue;
                        }
                        value(key2tval(n));
                        value(gval(n));
                    }
                }
                break;
            }
            case LUA_TFUNCTION: {
                Closure* c = gco2cl(o);
                reach(obj2gco(c->c.env));
                if (c->c.isC) {
                    for (int i = 0; i < c->c.nupvalues; ++i) value(&c->c.upvalue[i]);
                } else {
                    reach(obj2gco(c->l.p));
                    for (int i = 0; i < c->l.nupvalues; ++i) reach(obj2gco(c->l.upvals[i]));
                }
                break;
            }
            case LUA_TUSERDATA: {
                Udata* u = rawgco2u(o);
                if (u->uv.len != 1 && stdFile(u) < 0 && why_.empty()) why_ = "a userdata of another kind (a physics world)";
                if (u->uv.metatable) reach(obj2gco(u->uv.metatable));
                if (u->uv.env) reach(obj2gco(u->uv.env));
                break;
            }
            case LUA_TTHREAD:
                if (gco2th(o) != L_ && why_.empty()) why_ = "a coroutine";
                break;
            case LUA_TPROTO: {
                Proto* p = gco2p(o);
                for (int i = 0; i < p->sizek; ++i) value(&p->k[i]);
                for (int i = 0; i < p->sizep; ++i) reach(obj2gco(p->p[i]));
                if (p->source) reach(obj2gco(p->source));
                for (int i = 0; i < p->sizeupvalues; ++i) {
                    if (p->upvalues[i]) reach(obj2gco(p->upvalues[i]));
                }
                for (int i = 0; i < p->sizelocvars; ++i) {
                    if (p->locvars[i].varname) reach(obj2gco(p->locvars[i].varname));
                }
                break;
            }
            case LUA_TUPVAL: {
                UpVal* u = gco2uv(o);
                if (u->v != &u->u.value && why_.empty()) why_ = "an upvalue still open";
                value(u->v);
                break;
            }
            default:
                if (why_.empty()) why_ = "an object of an unknown kind";
        }
    }
    uint32_t id(GCObject* o) const { return o ? ids_.at(o) : 0; }
    void put(ByteWriter& w, const TValue* v) const {
        switch (ttype(v)) {
            case LUA_TNIL: w.u8(kNil); break;
            case LUA_TBOOLEAN: w.u8(bvalue(v) ? kTrue : kFalse); break;
            case LUA_TNUMBER:
                w.u8(kNumber);
                w.f64(nvalue(v));
                break;
            case LUA_TLIGHTUSERDATA: w.u8(kSelf); break;
            case LUA_TDEADKEY: w.u8(kDeadKey); break;
            default:
                w.u8(kObject);
                w.u32(id(gcvalue(v)));
        }
    }
    // A table keeps its parts as they lie unless a live key is an object, as the order of such keys comes from
    // addresses: then it is filled anew.
    static bool exact(const Table* t, const Node* empty) {
        if (t->node == empty) return true;
        for (int i = 0; i < sizenode(t); ++i) {
            const Node* n = &t->node[i];
            if (!ttisnil(gval(n)) && pointerKey(ttype(key2tval(n)))) return false;
        }
        return true;
    }
    void shell(ByteWriter& w, GCObject* o) const {
        switch (o->gch.tt) {
            case LUA_TSTRING: {
                const TString* s = rawgco2ts(o);
                w.u8(kString);
                w.bytes(getstr(s), s->tsv.len);
                break;
            }
            case LUA_TTABLE: {
                const Table* t = gco2h(o);
                const bool empty = t->node == sharedEmptyNode();
                w.u8(exact(t, sharedEmptyNode()) ? kTableExact : kTableRefilled);
                w.u32(uint32_t(t->sizearray));
                w.u32(empty ? 0 : uint32_t(sizenode(t)));
                break;
            }
            case LUA_TFUNCTION: {
                const Closure* c = gco2cl(o);
                w.u8(c->c.isC ? kCFunction : kLuaFunction);
                w.u32(c->c.nupvalues);
                if (c->c.isC) w.i64(int64_t(functionPlace(c->c.f)));
                break;
            }
            case LUA_TPROTO: w.u8(kProto); break;
            case LUA_TUPVAL: w.u8(kUpvalue); break;
            case LUA_TUSERDATA: {
                Udata* u = rawgco2u(o);
                const int file = stdFile(u);
                if (file >= 0) {
                    w.u8(kStdFile);
                    w.u32(uint32_t(file));
                } else {
                    w.u8(kUserdata);
                    w.bytes(u + 1, u->uv.len);
                }
                break;
            }
            case LUA_TTHREAD: w.u8(kMainThread); break;
        }
    }
    void body(ByteWriter& w, GCObject* o) const {
        switch (o->gch.tt) {
            case LUA_TTABLE: {
                const Table* t = gco2h(o);
                const Node* empty = sharedEmptyNode();
                w.u8(t->flags);
                w.u32(t->metatable ? id(obj2gco(t->metatable)) : 0);
                for (int i = 0; i < t->sizearray; ++i) put(w, &t->array[i]);
                if (t->node == empty) break;
                const int size = sizenode(t);
                if (exact(t, empty)) {
                    for (int i = 0; i < size; ++i) {
                        const Node* n = &t->node[i];
                        TValue key = *key2tval(n);
                        // (A key with no value lies there still, for the order of what follows it; an object as such a
                        // key is kept as a dead one, as the collector leaves it.)
                        if (ttisnil(gval(n)) && iscollectable(&key) && !ttisstring(&key)) key.tt = LUA_TDEADKEY;
                        put(w, &key);
                        put(w, gval(n));
                        w.i64(gnext(n) ? int64_t(gnext(n) - t->node) : -1);
                    }
                    w.i64(t->lastfree ? int64_t(t->lastfree - t->node) : -1);
                } else {
                    uint32_t live = 0;
                    for (int i = 0; i < size; ++i) live += !ttisnil(gval(&t->node[i]));
                    w.u32(live);
                    for (int i = 0; i < size; ++i) {
                        const Node* n = &t->node[i];
                        if (ttisnil(gval(n))) continue;
                        put(w, key2tval(n));
                        put(w, gval(n));
                    }
                }
                break;
            }
            case LUA_TFUNCTION: {
                const Closure* c = gco2cl(o);
                w.u32(id(obj2gco(c->c.env)));
                if (c->c.isC) {
                    for (int i = 0; i < c->c.nupvalues; ++i) put(w, &c->c.upvalue[i]);
                } else {
                    w.u32(id(obj2gco(c->l.p)));
                    for (int i = 0; i < c->l.nupvalues; ++i) w.u32(id(obj2gco(c->l.upvals[i])));
                }
                break;
            }
            case LUA_TPROTO: {
                const Proto* p = gco2p(o);
                w.u32(uint32_t(p->sizek));
                for (int i = 0; i < p->sizek; ++i) put(w, &p->k[i]);
                w.bytes(p->code, size_t(p->sizecode) * sizeof(Instruction));
                w.u32(uint32_t(p->sizep));
                for (int i = 0; i < p->sizep; ++i) w.u32(id(obj2gco(p->p[i])));
                w.bytes(p->lineinfo, size_t(p->sizelineinfo) * sizeof(int));
                w.u32(uint32_t(p->sizelocvars));
                for (int i = 0; i < p->sizelocvars; ++i) {
                    w.u32(p->locvars[i].varname ? id(obj2gco(p->locvars[i].varname)) : 0);
                    w.u32(uint32_t(p->locvars[i].startpc));
                    w.u32(uint32_t(p->locvars[i].endpc));
                }
                w.u32(uint32_t(p->sizeupvalues));
                for (int i = 0; i < p->sizeupvalues; ++i) w.u32(p->upvalues[i] ? id(obj2gco(p->upvalues[i])) : 0);
                w.u32(p->source ? id(obj2gco(p->source)) : 0);
                w.u32(uint32_t(p->linedefined));
                w.u32(uint32_t(p->lastlinedefined));
                w.u8(p->nups);
                w.u8(p->numparams);
                w.u8(p->is_vararg);
                w.u8(p->maxstacksize);
                break;
            }
            case LUA_TUPVAL: put(w, gco2uv(o)->v); break;
            case LUA_TUSERDATA: {
                const Udata* u = rawgco2u(o);
                w.u32(u->uv.metatable ? id(obj2gco(u->uv.metatable)) : 0);
                w.u32(u->uv.env ? id(obj2gco(u->uv.env)) : 0);
                break;
            }
            default: break;
        }
    }

    lua_State* L_;
    const void* self_;
    std::vector<const TValue*> roots_;
    std::unordered_map<GCObject*, uint32_t> ids_;
    std::vector<GCObject*> order_, work_;
    std::string why_;
};

class Putter {
public:
    Putter(lua_State* L, void* self, const Bytes& in) : L_(L), self_(self), r_(in) {}

    bool put(std::string& why) {
        if (L_->ci != L_->base_ci || L_->top != L_->base || L_->openupval != nullptr) {
            why = "the interpreter is in the middle of a call";
            return false;
        }
        if (r_.u32() != kMagic || r_.u32() != kVersion) {
            why = "not a kept interpreter of this form";
            return false;
        }
        lua_gc(L_, LUA_GCCOLLECT, 0);
        lua_gc(L_, LUA_GCSTOP, 0);
        // (What the interpreter held is let go without its finalizers: the standard files' would test their objects
        // against the kept one's metatable for files, and find another.)
        for (GCObject* o = G(L_)->rootgc; o; o = o->gch.next) {
            if (o->gch.tt == LUA_TUSERDATA) rawgco2u(o)->uv.metatable = nullptr;
        }
        const uint32_t count = r_.u32();
        objects_.assign(count + 1, nullptr);
        kinds_.assign(count + 1, 0);
        Table* placeholder = hvalue(gt(L_));
        for (uint32_t i = 1; i <= count; ++i) {
            const uint8_t kind = r_.u8();
            kinds_[i] = kind;
            switch (kind) {
                case kString: {
                    const Bytes text = r_.bytes();
                    objects_[i] = obj2gco(luaS_newlstr(L_, reinterpret_cast<const char*>(text.data()), text.size()));
                    break;
                }
                case kTableExact:
                case kTableRefilled: {
                    const int array = int(r_.u32()), nodes = int(r_.u32());
                    objects_[i] = obj2gco(luaH_new(L_, array, nodes));
                    break;
                }
                case kLuaFunction: objects_[i] = obj2gco(luaF_newLclosure(L_, int(r_.u32()), placeholder)); break;
                case kCFunction: {
                    const int ups = int(r_.u32());
                    Closure* c = luaF_newCclosure(L_, ups, placeholder);
                    c->c.f = functionAt(intptr_t(r_.i64()));
                    for (int k = 0; k < ups; ++k) setnilvalue(&c->c.upvalue[k]);
                    objects_[i] = obj2gco(c);
                    break;
                }
                case kProto: objects_[i] = obj2gco(luaF_newproto(L_)); break;
                case kUpvalue: objects_[i] = obj2gco(luaF_newupval(L_)); break;
                case kUserdata: {
                    const Bytes data = r_.bytes();
                    Udata* u = luaS_newudata(L_, data.size(), placeholder);
                    if (!data.empty()) std::memcpy(u + 1, data.data(), data.size());
                    objects_[i] = obj2gco(u);
                    break;
                }
                case kStdFile: {
                    const uint32_t which = r_.u32();
                    Udata* u = luaS_newudata(L_, sizeof(FILE*), placeholder);
                    FILE* f = which == 0 ? stdin : which == 1 ? stdout : stderr;
                    std::memcpy(u + 1, &f, sizeof f);
                    objects_[i] = obj2gco(u);
                    break;
                }
                case kMainThread: objects_[i] = obj2gco(L_); break;
                default: why = "an object of an unknown kind"; return false;
            }
        }
        for (uint32_t i = 1; i <= count; ++i) fill(i);
        global_State* g = G(L_);
        TValue v;
        take(&v);
        setobj(L_, registry(L_), &v);
        take(&v);
        setobj(L_, gt(L_), &v);
        for (int i = 0; i < NUM_TAGS; ++i) {
            const uint32_t t = r_.u32();
            g->mt[i] = t ? gco2h(objects_[t]) : nullptr;
        }
        g->gcpause = int(r_.u32());
        g->gcstepmul = int(r_.u32());
        lua_gc(L_, LUA_GCRESTART, 0);
        lua_gc(L_, LUA_GCCOLLECT, 0);
        return true;
    }

private:
    GCObject* object(uint32_t i) const {
        if (i == 0 || i >= objects_.size()) throw Error("a kept interpreter names an object it does not have");
        return objects_[i];
    }
    void take(TValue* v) {
        switch (r_.u8()) {
            case kNil: setnilvalue(v); break;
            case kFalse: setbvalue(v, 0); break;
            case kTrue: setbvalue(v, 1); break;
            case kNumber: setnvalue(v, r_.f64()); break;
            case kSelf: setpvalue(v, self_); break;
            case kDeadKey:
                v->value.gc = nullptr;
                v->tt = LUA_TDEADKEY;
                break;
            case kObject: {
                GCObject* o = object(r_.u32());
                v->value.gc = o;
                v->tt = o->gch.tt;
                break;
            }
            default: throw Error("a kept interpreter holds a value of an unknown kind");
        }
    }
    void fill(uint32_t i) {
        GCObject* o = objects_[i];
        switch (kinds_[i]) {
            case kTableExact:
            case kTableRefilled: {
                Table* t = gco2h(o);
                t->flags = r_.u8();
                const uint32_t meta = r_.u32();
                t->metatable = meta ? gco2h(object(meta)) : nullptr;
                for (int k = 0; k < t->sizearray; ++k) take(&t->array[k]);
                if (t->node == sharedEmptyNode()) break;
                const int size = sizenode(t);
                if (kinds_[i] == kTableExact) {
                    for (int k = 0; k < size; ++k) {
                        Node* n = gnode(t, k);
                        TValue key;
                        take(&key);
                        gkey(n)->value = key.value;
                        gkey(n)->tt = key.tt;
                        take(gval(n));
                        const int64_t next = r_.i64();
                        gnext(n) = next < 0 ? nullptr : gnode(t, int(next));
                    }
                    const int64_t free = r_.i64();
                    t->lastfree = free < 0 ? nullptr : gnode(t, int(free));
                } else {
                    for (uint32_t n = r_.u32(); n > 0; --n) {
                        TValue key, value;
                        take(&key);
                        take(&value);
                        setobj(L_, luaH_set(L_, t, &key), &value);
                    }
                }
                break;
            }
            case kLuaFunction: {
                Closure* c = gco2cl(o);
                c->l.env = gco2h(object(r_.u32()));
                c->l.p = gco2p(object(r_.u32()));
                for (int k = 0; k < c->l.nupvalues; ++k) c->l.upvals[k] = gco2uv(object(r_.u32()));
                break;
            }
            case kCFunction: {
                Closure* c = gco2cl(o);
                c->c.env = gco2h(object(r_.u32()));
                for (int k = 0; k < c->c.nupvalues; ++k) take(&c->c.upvalue[k]);
                break;
            }
            case kProto: {
                Proto* p = gco2p(o);
                p->sizek = int(r_.u32());
                p->k = luaM_newvector(L_, p->sizek, TValue);
                for (int k = 0; k < p->sizek; ++k) take(&p->k[k]);
                const Bytes code = r_.bytes();
                p->sizecode = int(code.size() / sizeof(Instruction));
                p->code = luaM_newvector(L_, p->sizecode, Instruction);
                if (!code.empty()) std::memcpy(p->code, code.data(), code.size());
                p->sizep = int(r_.u32());
                p->p = luaM_newvector(L_, p->sizep, Proto*);
                for (int k = 0; k < p->sizep; ++k) p->p[k] = gco2p(object(r_.u32()));
                const Bytes lines = r_.bytes();
                p->sizelineinfo = int(lines.size() / sizeof(int));
                p->lineinfo = luaM_newvector(L_, p->sizelineinfo, int);
                if (!lines.empty()) std::memcpy(p->lineinfo, lines.data(), lines.size());
                p->sizelocvars = int(r_.u32());
                p->locvars = luaM_newvector(L_, p->sizelocvars, LocVar);
                for (int k = 0; k < p->sizelocvars; ++k) {
                    const uint32_t name = r_.u32();
                    p->locvars[k].varname = name ? rawgco2ts(object(name)) : nullptr;
                    p->locvars[k].startpc = int(r_.u32());
                    p->locvars[k].endpc = int(r_.u32());
                }
                p->sizeupvalues = int(r_.u32());
                p->upvalues = luaM_newvector(L_, p->sizeupvalues, TString*);
                for (int k = 0; k < p->sizeupvalues; ++k) {
                    const uint32_t name = r_.u32();
                    p->upvalues[k] = name ? rawgco2ts(object(name)) : nullptr;
                }
                const uint32_t source = r_.u32();
                p->source = source ? rawgco2ts(object(source)) : nullptr;
                p->linedefined = int(r_.u32());
                p->lastlinedefined = int(r_.u32());
                p->nups = r_.u8();
                p->numparams = r_.u8();
                p->is_vararg = r_.u8();
                p->maxstacksize = r_.u8();
                break;
            }
            case kUpvalue: {
                UpVal* u = gco2uv(o);
                take(u->v);
                break;
            }
            case kUserdata:
            case kStdFile: {
                Udata* u = rawgco2u(o);
                const uint32_t meta = r_.u32(), env = r_.u32();
                u->uv.metatable = meta ? gco2h(object(meta)) : nullptr;
                u->uv.env = env ? gco2h(object(env)) : nullptr;
                break;
            }
            default: break;
        }
    }

    lua_State* L_;
    void* self_;
    ByteReader r_;
    std::vector<GCObject*> objects_;
    std::vector<uint8_t> kinds_;
};

}  // namespace

bool snapshotLua(lua_State* L, const void* self, Bytes& out, std::string& why) {
    return Keeper(L, self).keep(out, why);
}

bool restoreLua(lua_State* L, void* self, const Bytes& in, std::string& why) {
    try {
        return Putter(L, self, in).put(why);
    } catch (const std::exception& ex) {
        why = ex.what();
        lua_gc(L, LUA_GCRESTART, 0);
        return false;
    }
}

}  // namespace krol::lua

#endif
