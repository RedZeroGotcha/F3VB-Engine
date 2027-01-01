#include <cctype>
// v20: atores (ver actor.h).
#include "actor.h"
#include "vb_rules.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>

#include "b3d.h"
#include "gr2.h"
#include "model_build.h"
#include "proto.h"
#include "vfs.h"

namespace f3v {

namespace {

std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a'); return s; }
std::string stem(const std::string& f) { const std::size_t d = f.rfind('.'); return d == std::string::npos ? f : f.substr(0, d); }
std::string upper_ext(const std::string& f) { const std::size_t d = f.rfind('.'); std::string e = d == std::string::npos ? "" : f.substr(d + 1); for (char& c : e) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A'); return e; }

std::uint32_t proto_type(const std::string& kind) {
    if (kind == "CRT") return RT_CRT;
    if (kind == "ARM") return RT_ARM;
    if (kind == "WEA") return RT_WEA;
    if (kind == "USE") return RT_USE;
    if (kind == "DOR") return RT_DOR;
    if (kind == "AMO") return RT_AMO;
    if (kind == "CON") return RT_CON;
    return 0;
}

bool read_proto(const Vfs& vfs, const std::string& file, Prototype& p) {
    const std::string kind = upper_ext(file);
    std::vector<std::uint8_t> d;
    const std::uint32_t t = proto_type(kind);
    // o mapa cita "Critters00_TMCpl_Armstrong.CRT"; o .rht guarda "Critters00_TMCpl_Armstrong" com tipo CRT
    if (!vfs.read(stem(file), t, d) && !vfs.read_file(file, d)) return false;
    if (!parse_prototype(d.data(), d.size(), kind.empty() ? "?" : kind, p)) return false;
    // v22.4: arma de municao: o dano e o da municao (GIAM), achada pelo tipo (GIWP [1])
    if (p.ammo_type >= 0 && p.dmg_max <= 0) {
        static const Vfs* cached_for = nullptr;
        static std::map<int, std::pair<int, int>> ammo;                    // tipo -> dano min/max
        if (cached_for != &vfs) {
            ammo.clear(); cached_for = &vfs;
            for (const ResEntry* e : vfs.list(proto_type("AMO"))) {
                std::vector<std::uint8_t> ad; std::string err;
                Prototype A;
                if (vfs.read(*e, ad, err) && parse_prototype(ad.data(), ad.size(), "AMO", A) && A.ammo_id >= 0 && A.ammo_dmg_max > 0)
                    ammo.emplace(A.ammo_id, std::make_pair(A.ammo_dmg_min, A.ammo_dmg_max));
            }
        }
        const auto it = ammo.find(p.ammo_type);
        if (it != ammo.end()) { p.dmg_min = it->second.first; p.dmg_max = it->second.second; }
    }
    return true;
}

bool read_gr2_res(const Vfs& vfs, const std::string& name, std::uint32_t type, Gr2File& g) {
    std::vector<std::uint8_t> d;
    if (!vfs.read(name, type, d)) return false;
    std::string err;
    return load_gr2(d.data(), d.size(), g, err);
}

bool read_b3d_res(const Vfs& vfs, const std::string& name, B3dModel& m, std::string& err) {
    std::vector<std::uint8_t> d;
    if (!vfs.read(name, RT_MODEL, d)) { err = "modelo '" + name + "' nao existe na demo"; return false; }
    return load_b3d(d.data(), d.size(), m, err);
}

// regioes do corpo base cobertas por cada encaixe de parte (hipotese conferida com os prints do menu original)
const std::set<std::string>& covered_by(const std::string& slot) {
    static const std::map<std::string, std::set<std::string>> k = {
        {"Bod", {"chest", "waist", "upperarms"}},
        {"Fee", {"legs", "shins", "feet"}},
        {"Han", {"hands", "forearms"}},
    };
    static const std::set<std::string> none;
    const auto it = k.find(slot);
    return it == k.end() ? none : it->second;
}

// Os humanos da demo usam um ATLAS montado pela engine (512x512 com as texturas _LG de 256): pele no quadrante superior
// esquerdo, roupa do corpo (Bod) no inferior esquerdo e as partes pequenas (pes, maos, ombros, cabeca, costas, cabelo, barba,
// Pip-Boy) em celulas de 1/4 (medido nos B3D: HumMNor, HumMStr_*, HumFWir). Aqui desfazemos o atlas: a UV de cada malha volta
// para a sua propria textura. Os modelos que nao sao humanos (CR_Dog...) usam a textura inteira e ficam como estao.
void unatlas_human(Scene& sc) {
    for (Mesh& m : sc.meshes) {
        if (m.uv.empty() || m.material < 0 || static_cast<std::size_t>(m.material) >= sc.materials.size()) continue;
        const Material& mat = sc.materials[static_cast<std::size_t>(m.material)];
        std::string tex = mat.texture >= 0 && static_cast<std::size_t>(mat.texture) < sc.textures.size() ? lower(sc.textures[static_cast<std::size_t>(mat.texture)].name) : std::string();
        float umin = 1e9f, umax = -1e9f, vmin = 1e9f, vmax = -1e9f;
        for (std::uint32_t i : m.idx) { const float u = m.uv[2 * i], v = m.uv[2 * i + 1]; umin = std::min(umin, u); umax = std::max(umax, u); vmin = std::min(vmin, v); vmax = std::max(vmax, v); }
        if (umin > umax) continue;
        float x0, y0, size;
        if (tex.compare(0, 5, "skin_") == 0) { x0 = 0.f; y0 = 0.f; size = 0.5f; }
        else if (tex.compare(0, 3, "bod") == 0) { x0 = 0.f; y0 = 0.5f; size = 0.5f; }
        else { size = 0.25f; x0 = std::floor(((umin + umax) * 0.5f) / size) * size; y0 = std::floor(((vmin + vmax) * 0.5f) / size) * size; }
        for (std::size_t i = 0; i + 1 < m.uv.size(); i += 2) { m.uv[i] = (m.uv[i] - x0) / size; m.uv[i + 1] = (m.uv[i + 1] - y0) / size; }
    }
}

}  // namespace

bool read_prototype(const Vfs& vfs, const std::string& file, Prototype& p) { if (!read_proto(vfs, file, p)) return false; if (p.kind == "WEA" && p.modes.empty()) f3v::vb::fill_modes(file, p); return true; }   // v22.1; v24.3: arma sem modo no arquivo

const char* actor_anim_name(int a) {
    static const char* n[AN_COUNT] = {"parado", "andar", "correr", "ataque", "dano", "morte", "abrir",
                                       "parado em combate", "variacao parada", "entrar em combate", "sair do combate", "pegar", "usar", "mancar", "esquiva", "panico",
                                       "derrubado", "deitado", "levantando", "dano andando", "dano correndo", "varios golpes", "recarregar", "sacar a arma",
                                       "guardar a arma", "arremessar", "atordoado", "espasmo", "rajada", "coronhada", "deitar", "do script", "parado em pe"};
    return a >= 0 && a < AN_COUNT ? n[a] : "?";
}

bool Actor::lying() const {
    std::string n = clip_names[AN_IDLE];
    for (char& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return n.find("prone") != std::string::npos;
}
bool Actor::load_script_clip(const Vfs& vfs, const std::string& suffix) {
    const auto it = script_clips.find(suffix);
    int idx = it == script_clips.end() ? -2 : it->second;
    if (idx == -2) {
        idx = -1;
        if (raw_joints && !raw_joints->empty() && !anim_prefix.empty() && !parts.empty()) {
            const std::string base = anim_prefix + (suffix.size() > 1 && suffix[0] == '_' ? suffix.substr(1) : suffix);
            for (const std::string& cand : {base + "_01", base, base + "_02"}) {
                Gr2File g;
                if (!read_gr2_res(vfs, cand, RT_GR2, g)) continue;
                std::vector<RawClip> rc;
                raw_clips(g, *raw_joints, cand, rc);
                if (rc.empty()) continue;
                rc.resize(1);
                const B3dModel none;
                bool ok = true; int at = -1;
                for (ActorPart& p : parts) {
                    F3MFile f = build_model(none, cand, *raw_joints, rc, {}, nullptr, 1.0);
                    f.meshes.clear();
                    const std::size_t before = p.scene.clips.size();
                    p.scene.add(std::move(f));
                    if (p.scene.clips.size() != before + 1) { ok = false; break; }
                    if (at < 0) at = static_cast<int>(before); else if (at != static_cast<int>(before)) ok = false;
                }
                if (ok && at >= 0) { idx = at; break; }
            }
        }
        script_clips[suffix] = idx;
    }
    if (idx < 0) return false;
    clip_index[AN_SCRIPT] = idx;
    clip_names[AN_SCRIPT] = anim_prefix + suffix.substr(suffix[0] == '_' ? 1 : 0);
    return true;
}

bool Actor::lie_down(float now) {
    if (lying() || !has(AN_PRONE_IDLE)) return false;
    if (!has(AN_STAND)) { clip_index[AN_STAND] = clip_index[AN_IDLE]; clip_names[AN_STAND] = clip_names[AN_IDLE]; }   // para voltar depois
    clip_index[AN_IDLE] = clip_index[AN_PRONE_IDLE];
    clip_names[AN_IDLE] = clip_names[AN_PRONE_IDLE];
    play_then(has(AN_LAYDOWN) ? AN_LAYDOWN : AN_KNOCK, AN_IDLE, now, true);
    return true;
}
bool Actor::stand_up(float now) {
    if (!lying() || !has(AN_STAND)) return false;
    malfunction = false;
    clip_index[AN_IDLE] = clip_index[AN_STAND];
    clip_names[AN_IDLE] = clip_names[AN_STAND];
    play_then(AN_GETUP, AN_IDLE, now, true);
    return true;
}

void Actor::play_then(int first, int then, float now, bool then_loop) {
    if (!has(first)) { play(then, now, then_loop); queued = -1; return; }
    play(first, now, false);
    queued = then; queued_loop = then_loop;
}

void Actor::play(int anim, float now, bool loop) {
    if (anim < 0 || anim >= AN_COUNT) return;
    queued = -1;                                                           // trocar a mao cancela a fila (play_then poe de novo)
    if (anim == cur_anim && loop && anim_loop) return;
    if (blend && !door && anim != cur_anim) {                              // v23: o clipe que sai continua andando durante a mistura
        prev_anim = cur_anim; prev_start = anim_start; prev_loop = anim_loop; prev_reverse = anim_reverse; blend_start = now;
    }
    cur_anim = anim; anim_start = now; anim_loop = loop; anim_reverse = false;
}

float Actor::anim_length(int anim) const {
    if (anim < 0 || anim >= AN_COUNT || clip_index[anim] < 0 || parts.empty()) return 0;
    const Scene& sc = parts[0].scene;
    const std::size_t ci = static_cast<std::size_t>(clip_index[anim]);
    return ci < sc.clips.size() ? sc.clips[ci].duration : 0;
}

bool Actor::anim_done(float now) const { return !anim_loop && now - anim_start >= anim_length(cur_anim); }

void Actor::animate(float t) {
    if (queued >= 0 && anim_done(t)) {                                     // v23.1: fila (play_then): o segundo comeca onde o primeiro acabou
        const int q = queued; const bool ql = queued_loop;
        const float end = anim_start + anim_length(cur_anim);
        play(q, std::min(end, t), ql);
    }
    // v20: a animacao repete. O Scene::evaluate segura a ULTIMA pose depois do fim do clipe (6,67 s no Idle dos humanos), e o relogio
    // do jogo ja passa disso quando o menu aparece: por isso os personagens ficavam congelados. v21: animacao por papel (andar, ataque...);
    // as sem laco (ataque, dano, morte) param no ultimo quadro. v23: mistura com o clipe anterior por blend_len segundos.
    auto clip_time = [&](int role, float start, bool lp, bool rev, const Scene& sc, int& ci) {
        role = role >= 0 && role < AN_COUNT && clip_index[role] >= 0 ? role : AN_IDLE;
        ci = clip_index[role];
        const bool idle = role == AN_IDLE;
        const float local = idle ? t + phase : t - start;
        const bool loop = idle || lp;
        if (sc.clips.empty() || ci < 0 || static_cast<std::size_t>(ci) >= sc.clips.size()) { ci = -1; return 0.f; }
        const float d = sc.clips[static_cast<std::size_t>(ci)].duration;
        float tt = local;
        if (d > 1e-4f) {
            if (loop) { tt = std::fmod(tt, d); if (tt < 0) tt += d; }
            else tt = std::clamp(rev ? d - tt : tt, 0.f, d - 1e-4f);
        } else tt = 0;
        return tt;
    };
    const float w = blend_len > 1e-4f ? (t - blend_start) / blend_len : 1.f;
    const bool mixing = blend && prev_anim >= 0 && w >= 0.f && w < 1.f;
    const float ws = w * w * (3.f - 2.f * w);                                // entrada suave (ease in/out)
    for (ActorPart& p : parts) {
        int ci = -1;
        const float tt = clip_time(cur_anim, anim_start, anim_loop, anim_reverse, p.scene, ci);
        if (mixing) {
            int cp = -1;
            const float tp = clip_time(prev_anim, prev_start, prev_loop, prev_reverse, p.scene, cp);
            if (cp != ci || std::fabs(tp - tt) > 1e-3f) { p.scene.evaluate_blend(cp, tp, ci, tt, ws); continue; }
        }
        p.scene.evaluate(ci, tt);
    }
    if (has_weapon) weapon.scene.evaluate(-1, 0);
}

void Actor::model_matrix(float o[16]) const {
    const float c = std::cos(yaw), s = std::sin(yaw), k = scale;
    // colunas: X, Y, Z (com o espelho do Z do F3M de volta para o Z do jogo), translacao
    o[0] = c * k;  o[1] = 0; o[2] = -s * k; o[3] = 0;
    o[4] = 0;      o[5] = k; o[6] = 0;      o[7] = 0;
    o[8] = -s * k; o[9] = 0; o[10] = -c * k; o[11] = 0;
    o[12] = pos[0]; o[13] = pos[1]; o[14] = pos[2]; o[15] = 1;
}

void Actor::weapon_matrix(float o[16]) const {
    Mat4 a;
    model_matrix(a.m);
    if (hand_joint >= 0 && !parts.empty() && static_cast<std::size_t>(hand_joint) < parts[0].scene.joint_world.size()) a = mul(a, parts[0].scene.joint_world[static_cast<std::size_t>(hand_joint)]);
    std::memcpy(o, a.m, sizeof a.m);
}

bool build_actor(const Vfs& vfs, const MapEntity& e, Actor& out, std::string& err, const ActorBuildOptions& opt) {
    out = Actor();
    out.prototype = e.prototype;
    out.pos[0] = e.pos[0]; out.pos[1] = e.pos[1]; out.pos[2] = e.pos[2];
    out.yaw = e.yaw;
    auto note = [&](const std::string& s) { if (opt.log) opt.log->push_back(s); };
    Prototype P;
    if (!opt.model_override.empty()) {                                       // v22.2: so o modelo (navegador)
        if (!vfs.find(opt.model_override, RT_MODEL)) { err = "modelo '" + opt.model_override + "' nao existe"; return false; }
        P.model = opt.model_override; P.kind = opt.model_override.compare(0, 3, "Hum") == 0 ? "CRT" : "USE";
        if (P.model.size() >= 5 && P.model.compare(0, 3, "DS_") == 0 && lower(P.model).find("door") != std::string::npos) P.kind = "DOR";
    } else if (!read_proto(vfs, e.prototype, P)) { err = "prototipo '" + e.prototype + "' nao encontrado"; return false; }
    if (P.model.empty()) { err = "prototipo sem modelo"; return false; }
    if (opt.use_weapon_override) P.weapon = opt.weapon_override;
    const bool human = P.kind == "CRT" && P.model.size() >= 4 && P.model.compare(0, 3, "Hum") == 0;
    const ActorLook* look = human && opt.look && !opt.look->empty() ? opt.look : nullptr;
    if (look && P.model.size() >= 7) {                                       // HumMNor -> HumF/HumM + Nor/Fat/Str/Wir
        std::string m = P.model;
        if (look->set_sex) m[3] = look->female ? 'F' : 'M';
        if (look->body.size() == 3) m.replace(4, 3, look->body);
        if (m != P.model) {
            if (vfs.find(m, RT_MODEL)) P.model = m; else note("corpo '" + m + "' nao existe na demo");
        }
        if (!look->skin.empty()) P.skin = "Skin_Hum" + std::string(1, P.model[3]) + "_" + look->skin + "_LG";
    }
    out.model = P.model;

    // partes (humano): as do prototipo, trocadas pelas da armadura no mesmo encaixe
    std::vector<std::string> parts = human ? P.parts : std::vector<std::string>();
    std::map<std::string, std::string> part_tex = P.part_texture;
    if (human && !P.armor.empty()) {
        Prototype A;
        if (read_proto(vfs, P.armor, A)) {
            std::set<std::string> slots;
            for (const std::string& p : A.parts) slots.insert(part_slot(p));
            parts.erase(std::remove_if(parts.begin(), parts.end(), [&](const std::string& p) { return slots.count(part_slot(p)) > 0; }), parts.end());
            for (const std::string& p : A.parts) parts.push_back(p);
            for (const auto& kv : A.part_texture) part_tex[kv.first] = kv.second;
        } else note("armadura '" + P.armor + "' nao encontrada");
    }
    if (look) {
        for (const auto& kv : look->slots) {                                   // troca a parte de cada encaixe escolhido
            parts.erase(std::remove_if(parts.begin(), parts.end(), [&](const std::string& p) { return part_slot(p) == kv.first; }), parts.end());
            if (!kv.second.empty()) parts.push_back(kv.second);
        }
        if (!look->hair_color.empty())                                        // cor do cabelo: textura <Parte>_<cor>_LG das partes de pelo
            for (const std::string& p : parts) {
                const std::string sl = part_slot(p);
                if (sl == "Hai" || sl == "Pon" || sl == "Mus" || sl == "Bea") part_tex[p] = p + "_" + look->hair_color + "_LG";
            }
    }
    // arma na mao
    std::string held, weapon_class = "Una";
    if (P.kind == "CRT" && !P.weapon.empty() && opt.with_weapon) {
        Prototype W;
        if (read_proto(vfs, P.weapon, W) && !W.held_model.empty()) {
            held = W.held_model;
            out.weapon_vegs = W.vegs;                                             // v23: efeitos da arma (idle / ataque)
            const std::string l = lower(held);
            weapon_class = (l.find("minigun") != std::string::npos || l.find("rocket") != std::string::npos || l.find("flame") != std::string::npos ||
                            l.find("gatling") != std::string::npos || l.find("bozar") != std::string::npos) ? "2HH" : "1H";
        }
    }

    // esqueleto do modelo base
    std::vector<RawJoint> joints;
    {
        Gr2File g;
        if (read_gr2_res(vfs, P.model, RT_SKEL, g)) raw_skeleton(g, joints);
    }
    out.raw_joints = std::make_shared<std::vector<RawJoint>>(joints);
    // animacao parada
    std::vector<RawClip> clips;
    if (!joints.empty()) {
        std::vector<std::string> cands;
        if (human) {
            const std::string fam = P.model.substr(0, 4) + "_";
            for (const char* st : {"Def_", "Com_"}) cands.push_back(fam + st + weapon_class + "_Idle_01");
            cands.push_back(fam + "Def_Una_Idle_01");
            cands.push_back(fam + "Com_Una_Idle_01");
        } else {
            cands.push_back(P.model + "_Com_Una_Idle_01");
            cands.push_back(P.model + "_Def_Una_Idle_01");
        }
        for (const std::string& c : cands) {
            Gr2File g;
            if (!read_gr2_res(vfs, c, RT_GR2, g)) continue;
            raw_clips(g, joints, c, clips);
            if (!clips.empty()) { out.clip_name = c; break; }
        }
        if (clips.empty()) {                                   // qualquer "<modelo>_*Idle*"
            const std::string pre = lower(P.model + "_");
            for (const ResEntry* r : vfs.list(RT_GR2)) {
                const std::string n = lower(r->name);
                if (n.compare(0, pre.size(), pre) == 0 && n.find("idle") != std::string::npos) {
                    Gr2File g;
                    if (read_gr2_res(vfs, r->name, RT_GR2, g)) { raw_clips(g, joints, r->name, clips); if (!clips.empty()) { out.clip_name = r->name; break; } }
                }
            }
        }
    }

    // v22: porta (.DOR): o modelo tem o clipe <modelo>_Open_In_01 (ex.: DS_Vault13_Doors{1}Door01_Open_In_01). Fechada = quadro 0.
    if (clips.empty() && !joints.empty() && P.kind == "DOR") {
        const std::string pre = lower(P.model + "_");
        for (const ResEntry* r : vfs.list(RT_GR2)) {
            const std::string n = lower(r->name);
            if (n.compare(0, pre.size(), pre) == 0 && n.find("open") != std::string::npos) {
                Gr2File g;
                if (read_gr2_res(vfs, r->name, RT_GR2, g)) { raw_clips(g, joints, r->name, clips); if (!clips.empty()) { clips.resize(1); out.clip_name = r->name; break; } }
            }
        }
        if (!clips.empty()) {
            out.door = true; out.blend = false; out.clip_index[AN_OPEN] = 0; out.clip_names[AN_OPEN] = out.clip_name;
            out.cur_anim = AN_OPEN; out.anim_loop = false; out.anim_reverse = !out.door_closed_at_end; out.anim_start = -1e6f;   // parada fechada
        }
    }
    // v21: os outros papeis (andar, correr, ataque, dano, morte), cada um com candidatos em ordem; o 1o que existir na demo vale
    if (!clips.empty() && !out.door) {
        out.clip_index[AN_IDLE] = 0;
        out.clip_names[AN_IDLE] = out.clip_name;
        const std::string hl = lower(held);
        out.weapon_class = weapon_class;
        out.melee = held.empty() || hl.find("knife") != std::string::npos || hl.find("club") != std::string::npos || hl.find("sledge") != std::string::npos ||
                    hl.find("spear") != std::string::npos || hl.find("sword") != std::string::npos || hl.find("fist") != std::string::npos ||
                    hl.find("bat") != std::string::npos || hl.find("knuckle") != std::string::npos;
        std::vector<std::string> c[AN_COUNT];
        if (human) {
            const std::string f = P.model.substr(0, 4) + "_", w = weapon_class;
            c[AN_WALK] = {f + "Com_" + w + "_Walk_01", f + "Com_Una_Walk_01"};
            c[AN_RUN] = {f + "Com_Una_Run_01", f + "Com_" + w + "_Walk_01"};
            if (w == "Una") c[AN_ATTACK] = {f + "Com_Una_Punch_Jab_01", f + "Com_Una_Kick_Snap_01"};
            else if (w == "1H") c[AN_ATTACK] = out.melee ? std::vector<std::string>{f + "Com_1H_Melee_Slash_01", f + "Com_1H_Melee_Thrust_01"}
                                                         : std::vector<std::string>{f + "Com_1H_Gun_Shoot_01", f + "Com_1H_Gun_NoRecoil_01"};
            else c[AN_ATTACK] = {f + "Com_2HH_Gun_Burst_01", f + "Com_2HH_Gun_Shoot_01"};
            c[AN_HIT] = {f + "Com_" + w + "_DmgFr_01", f + "Com_Una_DmgFr_01"};
            c[AN_DEATH] = {f + "ProneB_Una_Death_01", f + "ProneF_Una_Death_01"};
            // v23: os clipes que faltavam (a demo tem 93 por humano; nomes conferidos na lista de recursos, docs/ANALISE_V23.md)
            c[AN_IDLE_COM] = {f + "Com_" + w + "_Idle_01", f + "Com_Una_Idle_01"};
            c[AN_FIDGET] = w == "Una" ? std::vector<std::string>{f + "Def_Una_Fidget_MedSkill_01", f + "Def_Una_Fidget_Medskill_02"}
                                      : std::vector<std::string>{f + "Def_" + w + "_Fidget_01"};
            c[AN_TO_COM] = {f + "Def_" + w + "_to_Com_01", f + "Def_Una_to_Com_01"};
            c[AN_TO_DEF] = {f + "Com_" + w + "_to_Def_01", f + "Com_Una_To_Def_01", f + "Com_Una_to_Def_01"};
            c[AN_PICKUP] = {f + "Def_Una_Pickup_01", f + "Com_Una_Pickup_01"};
            c[AN_USE] = {f + "Def_Una_Use_01"};
            c[AN_LIMP] = {f + "Com_Una_Limp_01"};
            c[AN_DODGE] = {f + "Com_" + w + "_Dodge_01", f + "Com_Una_Dodge_01"};
            c[AN_PANIC] = {f + "Com_Una_PanicRun_01"};
            // v23.1 (nomes conferidos na lista dos .grp da demo: HumM_Com_1H_Knock_ProneB_01, HumM_ProneB_1H_to_Com_01, HumM_Com_ProneB_2HH_to_Com_01...)
            c[AN_KNOCK] = {f + "Com_" + w + "_Knock_ProneB_01", f + "Com_Una_Knock_ProneB_01"};
            c[AN_PRONE_IDLE] = {f + "ProneB_Una_Idle_01"};
            c[AN_GETUP] = {f + "ProneB_" + w + "_to_Com_01", f + "Com_ProneB_" + w + "_to_Com_01", f + "ProneB_Una_to_Com_01"};
            c[AN_WALK_HIT] = {f + "Com_" + w + "_Walk_DmgFr_01", f + "Com_Una_Walk_DmgFr_01"};
            c[AN_RUN_HIT] = {f + "Com_Una_Run_DmgFr_01"};
            c[AN_HIT_MULT] = {f + "Com_" + w + "_DmgFrMult_01", f + "Com_Una_DmgFrMult_01"};
            c[AN_RELOAD] = {f + "Com_" + w + "_Maintenance_01"};
            c[AN_EQUIP] = {f + "Com_" + w + "_Equip_01", f + "Com_Una_Equip_01"};
            c[AN_UNEQUIP] = {f + "Com_" + w + "_Unequip_01", f + "Com_Una_Unequip_01"};
            c[AN_THROW] = {f + "Com_1H_Throw_01"};
            c[AN_STUN] = {f + "Com_" + w + "_Stunned_01", f + "Com_Una_Stunned_01"};
            c[AN_TWITCH] = {f + "ProneB_Una_Twitch_01"};
            c[AN_STAND] = {f + "Def_" + w + "_Idle_01", f + "Def_Una_Idle_01"};
            // v23.2: modos de ataque das armas (GWAM): rajada e coronhada da classe da arma (HumM_Com_1H_Gun_Burst_01, _2HH_Gun_Burst_01, _1H_Gun_Butt_01)
            out.anim_prefix = f;
            c[AN_BURST] = {f + "Com_" + w + "_Gun_Burst_01"};
            c[AN_BUTT] = {f + "Com_" + w + "_Gun_Butt_01", f + "Com_1H_Gun_Butt_01"};
        } else {
            const std::string m = P.model + "_";
            out.anim_prefix = m;
            c[AN_WALK] = {m + "Com_Una_Walk_01", m + "Def_Una_Walk_01"};
            c[AN_RUN] = {m + "Com_Una_Run_01", m + "Com_Una_Walk_02", m + "Com_Una_Walk_01"};
            c[AN_ATTACK] = {m + "Com_Una_Attack1_01", m + "Com_Una_Attack_01", m + "Com_Una_Bite_01"};
            c[AN_HIT] = {m + "Com_Una_DmgFr_01"};
            c[AN_DEATH] = {m + "ProneB_Una_Death_01", m + "ProneF_Una_Death_01", m + "Com_Una_Death_01"};
            c[AN_IDLE_COM] = {m + "Com_Una_Idle_01"};
            c[AN_FIDGET] = {m + "Def_Una_Fidget_01", m + "Com_Una_Fidget_01"};
            c[AN_DODGE] = {m + "Com_Una_Dodge_01"};
            // v23.1: as criaturas tambem tem queda, deitado, levantar, mancar e usar (CR_Dog_Com_Una_Knock_ProneB_01, CR_Dog_Com_Una_Limp_01...)
            c[AN_KNOCK] = {m + "Com_Una_Knock_ProneB_01", m + "Com_1H_Knock_ProneB_01"};
            c[AN_PRONE_IDLE] = {m + "ProneB_Una_Idle_01", m + "ProneB_Una_idle_01"};
            c[AN_GETUP] = {m + "ProneB_Una_to_Com_01", m + "ProneB_1H_to_Com_01"};
            c[AN_LIMP] = {m + "Com_Una_Limp_01", m + "Com_1H_Limp_01"};
            c[AN_USE] = {m + "Def_Una_Use_01", m + "Def_1H_Use_01"};
            c[AN_WALK_HIT] = {m + "Com_1H_Walk_DmgFr_01"};
            c[AN_RUN_HIT] = {m + "Com_1H_Run_DmgFr_01"};
            c[AN_HIT_MULT] = {m + "Com_Una_DmgFrMult_01", m + "Com_1H_DmgFrMult_01"};
            c[AN_TWITCH] = {m + "ProneB_Una_Twitch_01"};
            c[AN_LAYDOWN] = {m + "Com_Una_Laydown_ProneB_01"};
            // v23.1: criaturas de uma mao so (o Eyebot: CR_FloatingEyebot_Com_1H_Walk_01, Def_1H_Idle_01...): sem isto ele nao andava nem atacava
            auto add1h = [&](int role, std::initializer_list<const char*> v) { for (const char* x : v) c[role].push_back(m + x); };
            add1h(AN_WALK, {"Def_1H_Walk_01", "Com_1H_Walk_01"}); add1h(AN_RUN, {"Com_1H_Run_01", "Def_1H_Run_01"});
            add1h(AN_ATTACK, {"Com_1H_Attack1_01", "Com_1H_Gun_Shoot_01"}); add1h(AN_HIT, {"Com_1H_DmgFr_01"});
            add1h(AN_IDLE_COM, {"Com_1H_Idle_01"}); add1h(AN_FIDGET, {"Def_1H_Fidget_01"}); add1h(AN_DODGE, {"Com_1H_Dodge_01"});
            add1h(AN_TO_COM, {"Def_1H_to_Com", "Def_1H_to_Com_01"}); add1h(AN_TO_DEF, {"Com_1H_to_Def_01"});
            add1h(AN_STUN, {"Com_1H_Stunned_01", "Com_Una_Stunned_01"}); add1h(AN_RELOAD, {"Com_1H_Maintenance", "Com_1H_Maintenance_01"});
            add1h(AN_EQUIP, {"Com_1H_Equip_01"}); add1h(AN_UNEQUIP, {"Com_1H_Unequip_01"});
            c[AN_STAND] = {m + "Def_1H_Idle_01", m + "Def_Una_Idle_01", m + "Com_Una_Idle_01", m + "Com_1H_Idle_01"};
        }
        for (int role = AN_WALK; role < AN_COUNT; ++role)
            for (const std::string& cand : c[role]) {
                Gr2File g;
                if (!read_gr2_res(vfs, cand, RT_GR2, g)) continue;
                const std::size_t before = clips.size();
                raw_clips(g, joints, cand, clips);
                if (clips.size() > before) { clips.resize(before + 1); out.clip_index[role] = static_cast<int>(before); out.clip_names[role] = cand; break; }
            }
    }

    // v22.2: clipe escolhido pelo nome (navegador): vira o "parado"
    if (!opt.force_clip.empty() && !joints.empty()) {
        Gr2File g;
        const std::size_t before = clips.size();
        if (read_gr2_res(vfs, opt.force_clip, RT_GR2, g)) raw_clips(g, joints, opt.force_clip, clips);
        if (clips.size() > before) {
            clips.resize(before + 1);
            out.clip_index[AN_IDLE] = static_cast<int>(before); out.clip_names[AN_IDLE] = out.clip_name = opt.force_clip;
            out.door = false; out.cur_anim = AN_IDLE; out.anim_loop = true; out.anim_reverse = false; out.anim_start = 0;
        } else note("clipe '" + opt.force_clip + "' nao serve neste esqueleto");
    }

    // carregador de texturas com a troca de pele e das texturas proprias das partes
    const std::string skin = stem(P.skin);
    auto tex_loader = [&](const std::string& st) -> std::vector<std::uint8_t> {
        std::string want = st;
        const std::string l = lower(st);
        if (!skin.empty() && l.compare(0, 8, "skin_hum") == 0) want = skin;
        for (const auto& kv : part_tex) if (l.compare(0, kv.first.size() + 9, lower(kv.first) + "_default_") == 0) want = kv.second;
        std::vector<std::uint8_t> d;
        if (!vfs.read(want, RT_TGA, d) && want != st) vfs.read(st, RT_TGA, d);
        return d;
    };

    // corpo/modelo base
    B3dModel base;
    if (!read_b3d_res(vfs, P.model, base, err)) return false;
    // v23.2: props "v3" sem esqueleto (terminal da porta do Vault DS_Mesa_Console, carros, objetos das minas, a cabine do Supervisor):
    // a malha crua ja esta na escala do esqueleto (1/10 do mundo, open-vanburen G3D_FORMAT_FINDINGS "Raw-path scale"); antes recebiam o
    // fator dos modelos convertidos (100/1024) e ficavam 10x menores (o terminal sumia). Os modelos de efeito (kind FX) ficam como estavam.
    const bool v3_prop = base.v3 && joints.size() < 2 && e.kind != "FX";
    const bool scenery = e.kind == "DOR" || e.kind == "USE" || e.kind == "CON";   // v23.6: a regra da malha crua so vale para cenario
    const double ms = v3_prop ? 1.0 : guess_mesh_scale(base, joints, scenery);
    ModelBuildReport rep;
    {
        ActorPart bp;
        bp.name = P.model;
        bp.scene.add(build_model(base, P.model, joints, clips, tex_loader, &rep, ms));
        if (human) unatlas_human(bp.scene);
        bp.hidden.assign(bp.scene.meshes.size(), 0);
        out.parts.push_back(std::move(bp));
    }
    // partes
    std::set<std::string> covered;
    for (const std::string& part : parts) {
        const std::string slot = part_slot(part);
        std::string mname = P.model + "_" + part;
        B3dModel pm;
        std::string e2;
        if (!read_b3d_res(vfs, mname, pm, e2)) {
            const std::string alt = P.model.substr(0, 4) + "Nor_" + part;          // ex.: HumMStr_X sem modelo -> HumMNor_X
            if (alt == mname || !read_b3d_res(vfs, alt, pm, e2)) { note("parte '" + mname + "' nao existe na demo"); continue; }
            mname = alt;
        }
        ActorPart ap;
        ap.name = mname;
        ap.scene.add(build_model(pm, mname, joints, clips, tex_loader, nullptr, ms));
        unatlas_human(ap.scene);
        ap.hidden.assign(ap.scene.meshes.size(), 0);
        for (const std::string& c : covered_by(slot)) covered.insert(c);
        for (const Mesh& m : ap.scene.meshes)                                       // a parte traz a propria pele desta regiao
            if (m.material >= 0 && static_cast<std::size_t>(m.material) < ap.scene.materials.size()) covered.insert(lower(ap.scene.materials[static_cast<std::size_t>(m.material)].name));
        out.parts.push_back(std::move(ap));
    }
    {
        ActorPart& bp = out.parts[0];
        for (std::size_t i = 0; i < bp.scene.meshes.size(); ++i) {
            const int mi = bp.scene.meshes[i].material;
            if (mi >= 0 && static_cast<std::size_t>(mi) < bp.scene.materials.size() && covered.count(lower(bp.scene.materials[static_cast<std::size_t>(mi)].name))) bp.hidden[i] = 1;
        }
    }
    // arma
    if (!held.empty()) {
        B3dModel wm;
        std::string e3;
        if (read_b3d_res(vfs, held, wm, e3)) {
            std::vector<RawJoint> wj;
            Gr2File g;
            if (read_gr2_res(vfs, held, RT_SKEL, g)) raw_skeleton(g, wj);
            out.weapon.name = held;
            out.weapon.scene.add(build_model(wm, held, wj, {}, tex_loader, nullptr, guess_mesh_scale(wm, wj)));
            out.weapon.hidden.assign(out.weapon.scene.meshes.size(), 0);
            out.hand_joint = out.parts[0].scene.find_joint("R Handle");
            out.has_weapon = out.hand_joint >= 0;
            if (!out.has_weapon) note("sem osso 'R Handle' para a arma");
        } else note("arma '" + held + "': " + e3);
    }
    // altura (pose de bind)
    out.animate(0);
    float mn[3], mx[3];
    if (out.parts[0].scene.bounds(mn, mx)) { out.height = (mx[1] - mn[1]) * out.scale; for (int c = 0; c < 3; ++c) { out.bmin[c] = mn[c]; out.bmax[c] = mx[c]; } }
    // fase diferente por entidade (nao ficam todos sincronizados)
    out.phase = std::fmod(std::fabs(e.pos[0] * 0.37f + e.pos[2] * 0.73f), 7.f);
    out.script = !e.script.empty() ? e.script : P.script;   // o script da instancia no mapa vale mais que o do prototipo
    out.description = P.kind + " " + P.model + " (" + std::to_string(out.parts.size()) + " parte(s)" + (out.has_weapon ? ", arma " + held : std::string()) +
                      (out.clip_name.empty() ? ", sem animacao" : ", anim " + out.clip_name) + (ms == 1.0 ? ", malha em escala 1" : "") + ")";
    return true;
}

std::vector<std::string> list_model_clips(const Vfs& vfs, const std::string& model) {
    std::vector<std::string> out;
    const std::string pre = lower(model.compare(0, 3, "Hum") == 0 && model.size() >= 4 ? model.substr(0, 4) + "_" : model + "_");
    for (const ResEntry* r : vfs.list(RT_GR2)) { const std::string n = lower(r->name); if (n.compare(0, pre.size(), pre) == 0) out.push_back(r->name); }
    std::sort(out.begin(), out.end());
    return out;
}

}  // namespace f3v
