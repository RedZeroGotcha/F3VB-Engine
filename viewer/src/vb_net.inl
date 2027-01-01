// v24.3: rede por IP do Van Buren, so F3VB com F3VB (a camada e a net.h, a mesma do Tactics, mas um jogo nunca entra na partida do outro).
// Codigo e protocolo NOSSOS: o F3.exe tem cliente e servidor, mas a demo desligou o menu e o protocolo dele nao foi decifrado.
// Modelo: quem HOSPEDA e o dono do mundo: roda os scripts, a IA, as portas e os dialogos. Cada jogador e dono do PROPRIO personagem (posicao,
// vida, mochila): anda sem atraso, e o dano que ele da e pedido a quem hospeda. O cliente nao roda script nenhum (World::frozen).
//   quem hospeda -> todos: mapa, estado (globais, diario, relogio), quadro com o que mudou nos atores (15 por s), eventos (fala, som, efeito...)
//   cliente -> quem hospeda: ficha, posicao, golpes, "usar" (porta, console, pericia, conversa), mochila<->container, conversa
// O que chega nunca e confiavel: indice conferido, texto limitado, numero preso numa faixa.
enum : int { V_SHEET = 16, V_MAP, V_READY, V_PLACE, V_STATE, V_FRAME, V_POS, V_PLAYERS, V_HIT, V_HURT, V_HEAL, V_USE, V_EVENT, V_CHAT, V_BOX, V_DROP, V_PILE, V_TALK, V_TALKS, V_PICK, V_TRAVEL, V_GONE };
enum : int { NE_SPEECH = 0, NE_FLOAT, NE_MSG, NE_ANIM, NE_SOUND, NE_UNSOUND, NE_MAPSOUND, NE_MAPFX, NE_VEG, NE_UNVEG, NE_MODEL, NE_HURT, NE_FX, NE_LOG, NE_SAY };
enum : int { NU_USE = 1, NU_SKILL, NU_DOOR, NU_OPEN, NU_CLOSE, NU_STEAL };
struct VbPeer {
    int id = 0; Character c; std::vector<std::string> inv; int equip[4] = {-1, -1, -1, -1}; std::string weapon; int resist[6] = {0, 0, 0, 0, 0, 0}; int hp = 100, max_hp = 100; bool have = false, ready = false, dirty = true, dead = false, placed = false;
    int actor = -1, anim = 0; float x = 0, y = 0, z = 0, yaw = 0, seq = 0, ping = 0; bool loop = true;
    std::unique_ptr<ScriptInstance> di; std::unique_ptr<DialogSession> ds; int talk = -1;
};
struct NetAct { float x = 1e9f, y = 0, z = 0, yaw = 0, seq = 0; int hp = -1, anim = -1, flags = -1; };
struct VbNet {
    f3v::Net net; std::map<int, VbPeer> p; std::string server; bool pvp = false, applying = false, want_new = false; int epoch = 0, loaded = -1; float send_t = 0, state_t = 0, box_t = 0; double dead_at = -1, wait0 = 0; std::string sheet_sig, state_sig;
    std::unordered_map<int, NetAct> sent; std::vector<std::vector<std::uint8_t>> sticky; std::map<int, std::vector<std::string>> boxes; std::size_t piles = 0; std::map<int, int> fx, snd; int talk_ent = -1;
    int bytes_out = 0;
} N;

bool net_host() { return A.net_live && N.net.state() == f3v::Net::HOST; }
bool net_client() { return A.net_live && N.net.state() == f3v::Net::CLIENT; }
std::string net_clean(const std::string& s, std::size_t n) { std::string o; for (char ch : s) if (static_cast<unsigned char>(ch) >= 32 && o.size() < n) o += ch; return o; }
const Character* net_acting() { if (A.net_actor < 0) return nullptr; for (const auto& [id, q] : N.p) if (q.actor == A.net_actor) return &q.c; return nullptr; }
VbPeer* net_peer_of(int ai) { const LiveActor* L = actor(ai); if (!L || L->remote < 0) return nullptr; const auto it = N.p.find(L->remote); return it == N.p.end() ? nullptr : &it->second; }
int net_evasion(int ti) { const VbPeer* q = net_peer_of(ti); return q ? vb::evasion(q->c) : 0; }
bool net_has_item(const std::string& want, bool equipped) {      // mochila / maos de quem esta agindo
    for (const auto& [id, q] : N.p) if (q.actor == A.net_actor) { for (std::size_t i = 0; i < q.inv.size(); ++i) { if (equipped && std::find(q.equip, q.equip + 4, static_cast<int>(i)) == q.equip + 4) continue; if (lower_ascii(q.inv[i]).find(lower_ascii(want)) != std::string::npos || item_matches(q.inv[i], want)) return true; } } return false;
}
struct NetActAs { NetActAs(VbPeer& q) { A.net_actor = q.actor; } ~NetActAs() { A.net_actor = -1; } };      // os scripts chamados aqui enxergam ESTE jogador como o Protagonist
void net_all(int type, const f3v::NetOut& o, int except = -1) { for (auto& [id, q] : N.p) if (q.ready && id != except && id != N.net.me()) N.net.send(id, type, o); }
void net_event(f3v::NetOut& o, bool sticky = false) { if (sticky) N.sticky.push_back(o.d); net_all(V_EVENT, o); }
void net_tell(const std::string& t, int color) {      // mensagem so para quem esta agindo (chamada por say() e log_colored())
    const auto* c = net_acting(); if (!c) return; for (auto& [id, q] : N.p) if (&q.c == c) { f3v::NetOut o; if (color < 0) o.u8(NE_SAY).str(t); else o.u8(NE_LOG).str(t).u8(color); N.net.send(id, V_EVENT, o); }
}

// ---- ficha
void net_put_sheet(f3v::NetOut& o, const Character& c, const std::vector<std::string>& inv, const int* eqp, const std::string& weapon, const int* res, int hp, int mx) {
    o.str(c.name).u8(c.female).u8(std::clamp(c.age, 1, 200)); for (int v : c.special) o.u8(v); for (int v : c.skill_points) o.u8(std::clamp(v, 0, 255)); o.u8(static_cast<int>(c.tags.size())); for (int v : c.tags) o.u8(v); o.u8(static_cast<int>(c.traits.size())); for (int v : c.traits) o.u8(v); for (int v : c.look) o.i32(v);
    o.u8(static_cast<int>(std::min<std::size_t>(inv.size(), 200))); for (std::size_t i = 0; i < inv.size() && i < 200; ++i) o.str(inv[i]); for (int k = 0; k < 4; ++k) o.i32(eqp[k]); o.str(weapon); for (int k = 0; k < 6; ++k) o.u8(std::clamp(res[k], 0, 95)); o.u16(std::max(0, hp)).u16(mx);
}
bool net_get_sheet(f3v::NetIn& i, VbPeer& q) {
    Character c = A.pc_template; c.name = net_clean(i.str(), 16); c.female = i.u8() != 0; c.age = i.u8(); for (int& v : c.special) v = std::clamp(i.u8(), 1, 10); for (int& v : c.skill_points) v = std::clamp(i.u8(), 0, 200); c.tags.clear(); for (int k = std::min(i.u8(), 13); k > 0; --k) c.tags.insert(std::clamp(i.u8(), 1, 13)); c.traits.clear(); for (int k = std::min(i.u8(), 8); k > 0; --k) c.traits.insert(i.u8()); for (int& v : c.look) v = std::clamp(i.i32(), -1, 200);
    std::vector<std::string> inv; for (int k = std::min(i.u8(), 200); k > 0 && !i.bad; --k) inv.push_back(net_clean(i.str(), 96)); int e[4]; for (int& v : e) { v = i.i32(); if (v < -1 || v >= static_cast<int>(inv.size())) v = -1; } const std::string w = net_clean(i.str(), 96); int r[6]; for (int& v : r) v = std::min(i.u8(), 90); const int hp = i.u16(), mx = std::clamp(i.u16(), 1, 999); if (i.bad) return false;
    q.dirty = !q.have || w != q.weapon || c.look != q.c.look || c.female != q.c.female || c.name != q.c.name; q.c = c; q.inv = std::move(inv); std::copy(e, e + 4, q.equip); std::copy(r, r + 6, q.resist); q.weapon = w; q.hp = std::min(hp, mx); q.max_hp = mx; q.have = true; return true;
}
void net_send_sheet(bool force) {
    const LiveActor* P = player_actor(); std::vector<std::string> inv; for (const auto& it : A.inv) inv.push_back(it.file); const App::Item* w = eq(EQ_HAND1); static const int none[6] = {0, 0, 0, 0, 0, 0}; f3v::NetOut o; o.u8(N.net.me()); net_put_sheet(o, A.pc, inv, A.equip, w && w->P.kind == "WEA" ? w->file : std::string(), P ? P->resist : none, P ? P->hp : A.pc.hit_points(), P ? P->max_hp : A.pc.hit_points());
    const std::string sig(o.d.begin(), o.d.end() - 4); if (!force && sig == N.sheet_sig) return; N.sheet_sig = sig; if (N.net.state() == f3v::Net::CLIENT) N.net.send(0, V_SHEET, o); else for (auto& [id, q] : N.p) N.net.send(id, V_SHEET, o);
}

// ---- o boneco dos outros jogadores
void net_build(VbPeer& q) {
    MapEntity pe; pe.kind = "CRT"; pe.prototype = "Default_PC.CRT"; pe.name = "Player"; pe.pos = {q.x, q.y, q.z}; pe.yaw = q.yaw; const ActorLook look = look_of(q.c); ActorBuildOptions opt; opt.look = &look; opt.use_weapon_override = true; Prototype W; const bool ok = !q.weapon.empty() && read_prototype(A.vfs, q.weapon, W) && W.kind == "WEA"; opt.weapon_override = ok ? q.weapon : std::string();
    Actor na; std::string err; q.dirty = false; if (!build_actor(A.vfs, pe, na, err, opt)) { LOGF("rede: boneco de %s nao montou: %s", q.c.name.c_str(), err.c_str()); return; }
    LiveActor* L = actor(q.actor); if (!L) { auto u = std::make_unique<LiveActor>(); L = u.get(); q.actor = static_cast<int>(A.game_actors.size()); A.game_actors.push_back(std::move(u)); } else actor_gl_release(L->g);
    L->a = std::move(na); L->a.entity = -1; actor_gl_upload(L->a, L->g, A.aniso); L->remote = q.id; L->creature = true; L->hidden = !q.placed; L->name = q.c.name; L->team = 1; L->max_hp = q.max_hp; L->hp = q.hp; for (int k = 0; k < 7; ++k) L->special[k] = q.c.special[static_cast<std::size_t>(k)]; for (int k = 0; k < 6; ++k) L->resist[k] = q.resist[k]; L->a.pos[0] = q.x; L->a.pos[1] = q.y; L->a.pos[2] = q.z; L->a.yaw = q.yaw;
    if (ok) { L->weapon_name = W.name_id ? stf1(static_cast<int>(W.name_id)) : pretty_proto_name(q.weapon); L->dmg_type = W.damage_type; L->a.melee = W.modes.empty() || W.modes[0].range <= 5; L->atk_veg = !W.modes.empty() ? W.modes[0].fx : std::string(); if (L->atk_veg.empty()) for (const std::string& v : W.vegs) if (lower_ascii(v).find("_idle_") == std::string::npos) { L->atk_veg = v; break; } } else { L->a.melee = true; L->weapon_name.clear(); L->atk_veg.clear(); }
    LOGF("rede: %s (jogador %d) com %s", q.c.name.c_str(), q.id, ok ? q.weapon.c_str() : "as maos vazias");
}
void net_pose(LiveActor& L, int i, int anim, float seq, bool loop) {      // a animacao que o dono mandou
    if (anim < 0 || anim >= AN_COUNT || !L.a.has(anim) || (L.net_anim == anim && L.net_seq == seq)) return; const float now = static_cast<float>(A.t); L.net_anim = anim; L.net_seq = seq; if (!loop && L.a.cur_anim == anim) L.a.cur_anim = AN_IDLE; L.a.play(anim, now, loop);
    if (anim == AN_ATTACK || (L.a.has_weapon && !loop && (anim == AN_BURST || anim == AN_BUTT || anim == AN_THROW))) { if (!weapon_attack_fx(L, i)) sound_at(attack_sound(L), L.a.pos, 0.9f); }
}
// atores que esta maquina nao comanda: segue o que veio da rede. true = nao roda a IA daqui
bool net_puppet(int i, float dt) {
    if (!A.net_live || i == A.player) return false; LiveActor& L = *A.game_actors[static_cast<std::size_t>(i)]; if (L.remote < 0 && !net_client()) return false;
    if (L.net_has) { const float dx = L.net_pos[0] - L.a.pos[0], dz = L.net_pos[2] - L.a.pos[2], d = std::hypot(dx, dz), k = d > 15.f ? 1.f : std::min(1.f, dt * 11.f); L.a.pos[0] += dx * k; L.a.pos[2] += dz * k; L.a.pos[1] += (L.net_pos[1] - L.a.pos[1]) * k; float da = std::remainder(L.net_yaw - L.a.yaw, 2.f * kPi); L.a.yaw += da * std::min(1.f, dt * 14.f);
        if (L.creature && !L.dead && d > 0.05f && L.a.model.rfind("Hum", 0) == 0) { L.step_t -= dt; if (L.step_t <= 0) { L.step_t = L.a.cur_anim == AN_RUN ? 0.30f : 0.48f; sound_at("FX_Foot_Hum_" + floor_material() + "_Base.psf", L.a.pos, 0.35f); } } }
    if (L.creature && !L.dead && !L.a.anim_loop && L.a.anim_done(static_cast<float>(A.t)) && L.a.cur_anim != AN_KNOCK && L.a.queued < 0 && L.a.has(L.combat_pose ? AN_IDLE_COM : AN_IDLE) && !L.a.lying()) L.a.play(L.combat_pose ? AN_IDLE_COM : AN_IDLE, static_cast<float>(A.t), true);
    return true;
}
void net_set_dead(LiveActor& L, bool dead) {
    if (dead == L.dead) return; L.dead = dead; L.target = -1; L.path.clear(); L.down_until = L.getup_at = -1; if (dead) { L.hp = 0; L.hostile = false; if (L.breakable) return; L.fell = true; const std::string vp = voice_prefix(L); if (!vp.empty()) sound_at(vp + (vp == "MAFEYE" ? "BE" : "BA"), L.a.pos); } else { L.death_settled = false; L.fell = false; L.rag.reset(); L.net_anim = -1; L.a.play(AN_IDLE, static_cast<float>(A.t), true); }
}

// ---- dano: cada um manda no que e seu
// true = o golpe foi mandado para o dono do alvo
bool net_damage(LiveActor& T, int ti, const LiveActor* att, int ai, int dmg, int dtype, bool melee, bool knock) {
    if (!A.net_live || N.applying) return false; const bool by_player = ai == A.player || (att && att->remote >= 0); const bool fat = !T.breakable && ((att && att->a.weapon_class == "Una") || dtype == 2); const int fl = (melee ? 1 : 0) | (knock ? 2 : 0) | (fat ? 4 : 0) | 8;
    const auto show = [&] { const float h[3] = {T.a.pos[0], T.a.pos[1] + std::max(T.a.height, 3.f) + 0.5f, T.a.pos[2]}; world_text(std::to_string(dmg), h, 255, 70, 50); hit_fx(T, dtype, melee); };
    if (T.remote >= 0) {      // o alvo e outro jogador
        if (T.dead || (by_player && !N.pvp)) return true; f3v::NetOut o; o.u8(1).i32(T.remote).i32(dmg).u8(dtype).u8(fl).i32(ai == A.player ? -1 - N.net.me() : att && att->remote >= 0 ? -1 - att->remote : att && att->a.entity >= 0 ? att->a.entity : -100); if (net_host()) { N.net.send(T.remote, V_HURT, o); show(); if (!by_player && ai >= 0) A.world.notify_attack(id_of_actor(ai), kPlayerId, true, dmg); } else { N.net.send(0, V_HIT, o); show(); } return true;
    }
    if (net_client() && ti != A.player) { f3v::NetOut o; o.u8(0).i32(T.a.entity).i32(dmg).u8(dtype).u8(fl).i32(0); N.net.send(0, V_HIT, o); show(); return true; }
    if (net_host() && by_player && ai != A.player && ti == A.player && !N.pvp) return true;
    if (net_host() && ti != A.player && T.a.entity >= 0) { f3v::NetOut o; o.u8(NE_HURT).i32(T.a.entity).i32(dmg).u8(dtype).u8(melee); int ex = -1; if (att && att->remote >= 0) ex = att->remote; net_all(V_EVENT, o, ex); }
    return false;
}
void net_missed(std::int32_t aid, std::int32_t tid) { if (net_client() && aid == kPlayerId && tid >= kEntBase && tid < kPlayerId) { f3v::NetOut o; o.u8(0).i32(tid - kEntBase).i32(0).u8(0).u8(0).i32(0); N.net.send(0, V_HIT, o); } }
bool net_owns(const LiveActor& T) { return !A.net_live || (T.remote < 0 && (net_host() || &T == player_actor())); }
bool net_heal(LiveActor& T, int n) { if (net_owns(T)) return false; f3v::NetOut o; o.u8(T.remote >= 0 ? 1 : 0).i32(T.remote >= 0 ? T.remote : T.a.entity).i32(n); N.net.send(net_host() ? T.remote : 0, V_HEAL, o); return true; }
// o jogador que o inimigo ve primeiro (o mais perto e vivo)
int net_prey(const LiveActor& L) { int best = A.player; if (!A.net_live) return best; const LiveActor* P = actor(best); float bd = P && !P->dead ? dist2d(L, *P) : 1e9f; for (const auto& [id, q] : N.p) if (const LiveActor* R = actor(q.actor); R && !R->dead && !R->hidden && q.ready && dist2d(L, *R) < bd) { bd = dist2d(L, *R); best = q.actor; } return best; }
void net_fx(const std::string& veg, const float p[3], float yaw) { if (!A.net_live) return; f3v::NetOut o; o.u8(NE_FX).str(veg).f32(p[0]).f32(p[1]).f32(p[2]).f32(yaw); if (net_host()) net_event(o); else N.net.send(0, V_EVENT, o); }

// ---- usar coisas: o cliente pede, quem hospeda roda o script como se o cliente fosse o Protagonist
bool net_use(int what, int ent) { if (!net_client()) return false; f3v::NetOut o; o.u8(what).i32(ent); N.net.send(0, V_USE, o); return true; }
bool net_talk(int ent) { if (!net_client()) return false; f3v::NetOut o; o.i32(ent); N.net.send(0, V_TALK, o); N.talk_ent = ent; return true; }
void net_talk_send(VbPeer& q) {
    f3v::NetOut o; const bool on = q.ds && !q.ds->finished(); o.u8(on).i32(q.talk); if (on) { std::string t; for (auto it = q.ds->lines().rbegin(); it != q.ds->lines().rend(); ++it) if (it->who != "Jogador") { t = it->text; break; } o.str(t).u8(static_cast<int>(std::min<std::size_t>(q.ds->choices().size(), 20))); for (std::size_t k = 0; k < q.ds->choices().size() && k < 20; ++k) o.str(q.ds->choices()[k].text); } else { q.ds.reset(); q.di.reset(); q.talk = -1; } N.net.send(q.id, V_TALKS, o);
}
void net_talk_open(VbPeer& q, int ent) {
    const MapData& m = A.game_map.map(); if (ent < 0 || ent >= static_cast<int>(m.entities.size())) return; const auto cands = A.scripts.match_dialogue(entity_text(m.entities[static_cast<std::size_t>(ent)])); std::vector<std::uint8_t> b; std::string err; if (cands.empty() || !A.scripts.read(cands[0].path, b)) return; q.ds.reset(); q.di = ScriptInstance::from_bytes(b, cands[0].name, 3000 + ent + q.id, 19, err); if (!q.di) return; NetActAs as(q); A.world.bind_dialog(*q.di, kEntBase + ent); q.talk = ent; q.ds = std::make_unique<DialogSession>(*q.di, &A.stf); q.ds->start(); LOGF("rede: %s conversa com a entidade %d", q.c.name.c_str(), ent); net_talk_send(q);
}
void net_pick(std::size_t i) { f3v::NetOut o; o.u8(static_cast<int>(i)); N.net.send(0, V_PICK, o); }
void net_talk_close() { if (net_client() && N.talk_ent >= 0) { f3v::NetOut o; o.u8(255); N.net.send(0, V_PICK, o); N.talk_ent = -1; } }
bool net_travel(const std::string& map, int entry) { if (!net_client()) return false; f3v::NetOut o; o.str(map).i32(entry); N.net.send(0, V_TRAVEL, o); return true; }
bool net_drop(const std::string& file, const std::string& name, const float p[3], float yaw) { if (!net_client()) return false; f3v::NetOut o; o.str(file).str(name).f32(p[0]).f32(p[1]).f32(p[2]).f32(yaw); N.net.send(0, V_DROP, o); return true; }

// ---- quem hospeda repete para os clientes o que os scripts fazem na tela
void net_wrap_world() {
    if (!net_host()) return; auto& h = A.world.host; const auto s0 = h.speech; h.speech = [s0](std::int32_t id, const std::string& t, float s, std::uint32_t c) { s0(id, t, s, c); f3v::NetOut o; o.u8(NE_SPEECH).i32(id).str(t).f32(s).i32(static_cast<int>(c)); net_event(o); };
    const auto f0 = h.float_text; h.float_text = [f0](std::int32_t id, const std::string& t, std::uint32_t c) { f0(id, t, c); f3v::NetOut o; o.u8(NE_FLOAT).i32(id).str(t).i32(static_cast<int>(c)); net_event(o); };
    const auto m0 = h.message; h.message = [m0](const std::string& t) { m0(t); if (A.net_actor < 0) { f3v::NetOut o; o.u8(NE_MSG).str(t); net_event(o); } };
    const auto a0 = h.play_anim; h.play_anim = [a0](std::int32_t id, std::int32_t an, std::int32_t d) { const float r = a0(id, an, d); f3v::NetOut o; o.u8(NE_ANIM).i32(id).i32(an).i32(d); net_event(o); return r; };
    const auto n0 = h.sound; h.sound = [n0](std::int32_t id, const std::string& f) { const int k = n0(id, f); f3v::NetOut o; o.u8(NE_SOUND).i32(id).str(f).i32(k); net_event(o); return k; };
    const auto r0 = h.remove_sound; h.remove_sound = [r0](std::int32_t k) { r0(k); f3v::NetOut o; o.u8(NE_UNSOUND).i32(k); net_event(o); };
    const auto p0 = h.map_sound; h.map_sound = [p0](const std::string& n, bool on) { p0(n, on); f3v::NetOut o; o.u8(NE_MAPSOUND).str(n).u8(on); net_event(o, true); };
    const auto e0 = h.map_effect; h.map_effect = [e0](const std::string& n, bool on) { e0(n, on); f3v::NetOut o; o.u8(NE_MAPFX).str(n).u8(on); net_event(o, true); };
    const auto v0 = h.attach_veg; h.attach_veg = [v0](std::int32_t id, const std::string& v) { const int k = v0(id, v); f3v::NetOut o; o.u8(NE_VEG).i32(id).str(v).i32(k); net_event(o, true); return k; };
    const auto u0 = h.remove_veg; h.remove_veg = [u0](std::int32_t k) { u0(k); f3v::NetOut o; o.u8(NE_UNVEG).i32(k); net_event(o, true); };
    const auto d0 = h.set_model; h.set_model = [d0](std::int32_t id, const std::string& m) { d0(id, m); f3v::NetOut o; o.u8(NE_MODEL).i32(id).str(m); net_event(o, true); };
    h.others = [](std::vector<std::array<float, 2>>& v) { for (const auto& [id, q] : N.p) if (q.ready && !q.dead && q.actor >= 0) v.push_back({q.x, q.z}); };
}
void net_apply_event(f3v::NetIn& i) {
    const int k = i.u8(); auto& h = A.world.host; const auto it = N.p.find(0); const int self = A.net_actor; struct Back { int s; ~Back() { A.net_actor = s; } } back{self}; A.net_actor = it != N.p.end() ? it->second.actor : -1;      // o "Protagonist" dos eventos e quem hospeda
    const auto live = [&] { const LiveActor* L = nullptr; (void)L; return A.mode == Mode::Game || A.mode == Mode::Options || A.mode == Mode::CharGen; }; if (!live()) return;
    if (k == NE_SPEECH) { const int id = i.i32(); const std::string t = i.str(); const float s = std::clamp(i.f32(), 0.f, 60.f); const auto c = static_cast<std::uint32_t>(i.i32()); if (!i.bad && h.speech) h.speech(id, net_clean(t, 600), s, c); }
    else if (k == NE_FLOAT) { const int id = i.i32(); const std::string t = i.str(); const auto c = static_cast<std::uint32_t>(i.i32()); if (!i.bad && h.float_text) h.float_text(id, net_clean(t, 200), c); }
    else if (k == NE_MSG) { const std::string t = net_clean(i.str(), 600); if (!i.bad && h.message) h.message(t); }
    else if (k == NE_ANIM) { const int id = i.i32(), an = i.i32(), d = i.i32(); if (!i.bad && h.play_anim) h.play_anim(id, an, d); }
    else if (k == NE_SOUND) { const int id = i.i32(); const std::string f = i.str(); const int s = i.i32(); if (!i.bad && h.sound) N.snd[s] = h.sound(id, net_clean(f, 96)); }
    else if (k == NE_UNSOUND) { const int s = i.i32(); if (N.snd.count(s) && h.remove_sound) { h.remove_sound(N.snd[s]); N.snd.erase(s); } }
    else if (k == NE_MAPSOUND || k == NE_MAPFX) { const std::string n = i.str(); const bool on = i.u8() != 0; if (!i.bad) { if (k == NE_MAPSOUND && h.map_sound) h.map_sound(n, on); if (k == NE_MAPFX && h.map_effect) h.map_effect(n, on); } }
    else if (k == NE_VEG) { const int id = i.i32(); const std::string f = i.str(); const int s = i.i32(); if (!i.bad && h.attach_veg) N.fx[s] = h.attach_veg(id, net_clean(f, 96)); }
    else if (k == NE_UNVEG) { const int s = i.i32(); if (N.fx.count(s) && h.remove_veg) { h.remove_veg(N.fx[s]); N.fx.erase(s); } }
    else if (k == NE_MODEL) { const int id = i.i32(); const std::string f = i.str(); if (!i.bad && h.set_model) h.set_model(id, net_clean(f, 96)); }
    else if (k == NE_HURT) { const int e = i.i32(), d = i.i32(), t = i.u8(); const bool ml = i.u8() != 0; if (LiveActor* T = actor(actor_of_id(kEntBase + e)); T && !i.bad) { const float p[3] = {T->a.pos[0], T->a.pos[1] + std::max(T->a.height, 3.f) + 0.5f, T->a.pos[2]}; world_text(std::to_string(d), p, 255, 70, 50); hit_fx(*T, t, ml); } }
    else if (k == NE_FX) { const std::string f = i.str(); float p[4]; for (float& v : p) v = i.f32(); if (!i.bad && A.vfx_on) A.vfx.start(net_clean(f, 96), p[0], p[1], p[2], p[3], false, "net"); }
    else if (k == NE_LOG) { const std::string t = net_clean(i.str(), 600); const int c = i.u8(); A.net_actor = -1; if (!i.bad) log_colored(t, std::clamp(c, 0, 4)); } else if (k == NE_SAY) { const std::string t = net_clean(i.str(), 600); A.net_actor = -1; if (!i.bad) { A.toast = t; A.toast_until = A.t + 3.5; } }
}

// ---- estado do mundo
std::string net_state_text() {
    std::string g; for (const auto& [k, v] : A.world.globals) g += k + "=" + std::to_string(v) + "|"; g += "\n"; for (const auto& t : A.world.journal) g += std::to_string(t.id) + ":" + std::to_string(t.state) + ":" + join_ints(t.entries) + "|"; return g;
}
void net_state_apply(const std::string& s) {
    const std::size_t nl = s.find('\n'); if (nl == std::string::npos) return; for (std::size_t p = 0; p < nl;) { std::size_t q = s.find('|', p); if (q == std::string::npos || q > nl) break; const std::string r = s.substr(p, q - p); const std::size_t e = r.rfind('='); if (e != std::string::npos) A.world.globals[r.substr(0, e)] = std::atoi(r.c_str() + e + 1); p = q + 1; }
    std::vector<f3v::wrt::JournalTask> j; for (std::size_t p = nl + 1; p < s.size() && j.size() < 200;) { std::size_t q = s.find('|', p); if (q == std::string::npos) break; const std::string r = s.substr(p, q - p); f3v::wrt::JournalTask t; int n = 0; if (std::sscanf(r.c_str(), "%d:%d:%n", &t.id, &t.state, &n) >= 2 && n > 0) { for (int e : split_ints(r.substr(static_cast<std::size_t>(n)))) t.entries.push_back(e); j.push_back(t); } p = q + 1; } A.world.journal = std::move(j);
}
int net_flags(const LiveActor& L) { return (L.dead ? 1 : 0) | (L.hidden ? 2 : 0) | (L.hostile ? 4 : 0) | (L.a.door_open ? 8 : 0) | (L.a.anim_loop ? 16 : 0) | (L.combat_pose ? 32 : 0) | (A.world.locked(kEntBase + L.a.entity) ? 64 : 0); }
void net_frame() {
    f3v::NetOut o; o.u8(N.epoch & 255); const std::size_t at = o.d.size(); o.u16(0); int n = 0;
    for (const auto& u : A.game_actors) { const LiveActor& L = *u; if (L.a.entity < 0 || L.remote >= 0) continue; NetAct& s = N.sent[L.a.entity]; const int f = net_flags(L); if (std::fabs(s.x - L.a.pos[0]) < 0.02f && std::fabs(s.z - L.a.pos[2]) < 0.02f && std::fabs(s.y - L.a.pos[1]) < 0.05f && std::fabs(s.yaw - L.a.yaw) < 0.02f && s.hp == L.hp && s.anim == L.a.cur_anim && s.seq == L.a.anim_start && s.flags == f) continue; s = {L.a.pos[0], L.a.pos[1], L.a.pos[2], L.a.yaw, L.a.anim_start, L.hp, L.a.cur_anim, f}; o.u16(L.a.entity).u8(f).f32(s.x).f32(s.y).f32(s.z).f32(s.yaw).u16(std::max(0, L.hp)).u8(L.a.cur_anim).f32(s.seq); ++n; }
    if (n) { const std::uint16_t k = static_cast<std::uint16_t>(n); std::memcpy(&o.d[at], &k, 2); net_all(V_FRAME, o); N.bytes_out += static_cast<int>(o.d.size()); }
}
void net_frame_apply(f3v::NetIn& i) {
    if (i.u8() != (N.epoch & 255) || N.loaded != N.epoch) return; bool doors = false; for (int n = i.u16(); n > 0 && !i.bad; --n) { const int e = i.u16(), f = i.u8(); float p[4]; for (float& v : p) v = i.f32(); const int hp = i.u16(), an = i.u8(); const float seq = i.f32(); if (i.bad) break; LiveActor* L = actor(actor_of_id(kEntBase + e)); if (!L) continue; const int ai = actor_of_id(kEntBase + e);
        if (!L->net_has || std::hypot(p[0] - L->a.pos[0], p[2] - L->a.pos[2]) > 15.f) { L->a.pos[0] = p[0]; L->a.pos[1] = p[1]; L->a.pos[2] = p[2]; L->a.yaw = p[3]; } L->net_has = true; L->net_pos[0] = p[0]; L->net_pos[1] = p[1]; L->net_pos[2] = p[2]; L->net_yaw = p[3]; L->hp = hp; L->hidden = (f & 2) != 0; L->hostile = (f & 4) != 0; L->combat_pose = (f & 32) != 0; A.world.set_locked(kEntBase + e, (f & 64) != 0);
        if (L->a.door) { if (L->a.door_open != ((f & 8) != 0)) { toggle_door(*L); doors = true; } continue; } net_set_dead(*L, (f & 1) != 0); if (L->creature) net_pose(*L, ai, an, seq, (f & 16) != 0); }
    if (doors) update_door_blockers();
}
void net_me(f3v::NetOut& o) { const LiveActor* P = player_actor(); o.u8(N.net.me()); if (!P) { o.u8(255); return; } o.u8(P->a.cur_anim).f32(P->a.pos[0]).f32(P->a.pos[1]).f32(P->a.pos[2]).f32(P->a.yaw).f32(P->a.anim_start).u8((P->a.anim_loop ? 1 : 0) | (P->dead ? 2 : 0) | (P->combat_pose ? 4 : 0)).u16(std::max(0, P->hp)).u16(P->max_hp); }
void net_pos_apply(f3v::NetIn& i, int must) {
    const int id = i.u8(), an = i.u8(); if (an == 255) return; float p[5]; for (float& v : p) v = i.f32(); const int f = i.u8(), hp = i.u16(), mx = i.u16(); if (i.bad || id == N.net.me() || (must >= 0 && id != must)) return; const auto it = N.p.find(id); if (it == N.p.end()) return; VbPeer& q = it->second; q.x = p[0]; q.y = p[1]; q.z = p[2]; q.yaw = p[3]; q.seq = p[4]; q.anim = an; q.loop = (f & 1) != 0; q.dead = (f & 2) != 0; q.max_hp = std::clamp(mx, 1, 999); q.hp = std::min(hp, q.max_hp); LiveActor* L = actor(q.actor); if (!L) { q.placed = true; return; }
    if (!q.placed) { q.placed = true; L->a.pos[0] = p[0]; L->a.pos[1] = p[1]; L->a.pos[2] = p[2]; } L->hidden = false; L->net_has = true; L->net_pos[0] = p[0]; L->net_pos[1] = p[1]; L->net_pos[2] = p[2]; L->net_yaw = p[3]; L->hp = q.hp; L->max_hp = q.max_hp; L->combat_pose = (f & 4) != 0; net_set_dead(*L, q.dead); net_pose(*L, q.actor, an, p[4], q.loop);
}
// de volta ao jogo depois de morrer (na rede ninguem perde a partida): ao lado de outro jogador, com metade da vida. Regra NOSSA
void net_place_near(const float c[3]) { LiveActor* P = player_actor(); if (!P) return; for (int k = 0; k < 24; ++k) { const float a = static_cast<float>(k + N.net.me() * 3) * 0.785f, r = 3.f + 1.5f * static_cast<float>(k / 8), x = c[0] + std::cos(a) * r, z = c[2] + std::sin(a) * r; float y; if (A.ground.blocked(x, z) || !A.ground.height(x, z, c[1] + 2.f, y) || std::fabs(y - c[1]) > 3.f) continue; P->path.clear(); P->a.pos[0] = x; P->a.pos[1] = y; P->a.pos[2] = z; break; } A.cam.tx = P->a.pos[0]; A.cam.ty = P->a.pos[1]; A.cam.tz = P->a.pos[2]; clamp_camera(); }
bool net_respawn() {
    if (!A.net_live) return false; LiveActor* P = player_actor(); if (!P) return true; net_set_dead(*P, false); P->hp = std::max(1, P->max_hp / 2); P->fatigue = 0; P->hit_at = -1; P->cooldown = 0; P->one_shot = false; P->shock_until = P->shock_fall_at = -1; P->trans_until = -1; for (const auto& [id, q] : N.p) if (q.ready && !q.dead && q.placed) { const float c[3] = {q.x, q.y, q.z}; net_place_near(c); break; }
    for (auto& L : A.game_actors) if (L->target == A.player) L->target = -1; update_digits(); log_colored("You get back up.", 0); return true;
}

// ---- entrar, sair
void net_log(const std::string& t) { A.log_lines.push_back("-" + t); LOGF("rede: %s", t.c_str()); }
void net_leave() { if (!A.net_live && N.net.state() == f3v::Net::OFF) return; N.net.close(); for (auto& [id, q] : N.p) if (LiveActor* L = actor(q.actor)) L->hidden = true; N.p.clear(); N.sticky.clear(); N.sent.clear(); N.fx.clear(); N.snd.clear(); N.loaded = -1; A.net_live = false; A.net_actor = -1; A.world.frozen = false; LOGF("rede: fora"); }
bool net_do_host(std::string& err, bool from_save) {
    net_leave(); const std::string nm = A.pc.name.empty() ? "Player" : A.pc.name; if (!N.net.host(std::clamp(static_cast<int>(setting("NetPort", static_cast<float>(f3v::kNetPort))), 1024, 65535), f3v::NET_VANBUREN, F3VB_VERSION, nm, N.server.empty() ? nm + "'s game" : N.server, std::clamp(static_cast<int>(setting("NetPlayers", 4)), 2, 8), A.cfg.get("NetPassword"), err)) return false;
    A.net_live = true; N.epoch = 0; N.loaded = -1; N.sheet_sig.clear(); if (from_save) { if (!load_game(err)) { net_leave(); return false; } } else { A.notes.clear(); start_loading(A.game_map_name); } return true;
}
bool net_do_join(const std::string& addr, std::string& err) { net_leave(); const std::string nm = A.pc.name.empty() ? "Player" : A.pc.name; if (!N.net.join(addr, f3v::NET_VANBUREN, F3VB_VERSION, nm, A.cfg.get("NetPassword"), err)) return false; N.wait0 = A.t; N.epoch = 0; N.loaded = -1; N.sheet_sig.clear(); return true; }
void net_send_map(int to) { f3v::NetOut o; o.u8(N.epoch & 255).str(A.pending_map.empty() ? A.game_map.map().name : A.pending_map).i32(N.want_new ? A.next_entry_id : -1).u8(N.pvp).i32(A.world.time_ms); o.str(net_state_text()); N.net.send(to, V_MAP, o); }
void net_map_change() {      // chamado por start_loading
    for (auto& [id, q] : N.p) { q.actor = -1; q.ready = false; q.dirty = true; q.placed = false; q.ds.reset(); q.di.reset(); q.talk = -1; } N.sent.clear(); N.sticky.clear(); N.boxes.clear(); N.piles = 0; N.fx.clear(); N.snd.clear(); A.net_actor = -1; if (!net_host()) return; ++N.epoch; N.want_new = true; net_send_map(-1); N.want_new = false; LOGF("rede: mapa %s para todos (%d)", A.pending_map.c_str(), N.epoch);
}
void net_say(const std::string& t0) { const std::string t = net_clean(t0, 120); if (!A.net_live || t.empty()) return; f3v::NetOut o; if (net_host()) { const std::string l = A.pc.name + ": " + t; log_colored(l, 0); o.str(l); net_all(V_CHAT, o); } else { o.str(t); N.net.send(0, V_CHAT, o); } }

void net_box_changed(int k);
void net_message(const f3v::NetMsg& m) {
    f3v::NetIn i(m.d); const bool host = N.net.state() == f3v::Net::HOST; VbPeer* q = nullptr; if (host) { const auto it = N.p.find(m.from); if (it == N.p.end()) return; q = &it->second; } const bool game = N.loaded == N.epoch && A.player >= 0 && A.pending_map.empty();
    if (m.type == V_SHEET) { const int id = i.u8(); if (host ? id != m.from : id == N.net.me()) return; VbPeer& r = N.p[id]; r.id = id; const bool first = !r.have; if (!net_get_sheet(i, r)) return;
        if (LiveActor* L = actor(r.actor)) { for (int k = 0; k < 6; ++k) L->resist[k] = r.resist[k]; } if (host) { f3v::NetOut o; o.d = m.d; for (auto& [k, z] : N.p) if (k != id && z.have) { N.net.send(k, V_SHEET, o); if (first) { f3v::NetOut u; u.u8(k); net_put_sheet(u, z.c, z.inv, z.equip, z.weapon, z.resist, z.hp, z.max_hp); N.net.send(id, V_SHEET, u); } } if (first) { net_send_sheet(true); net_log(r.c.name + " joined the game."); if (A.mode == Mode::Game || !A.pending_map.empty()) net_send_map(id); } } return; }
    if (m.type == V_CHAT) { const std::string t = net_clean(i.str(), 160); if (t.empty()) return; if (host) { const std::string l = q->c.name + ": " + t; log_colored(l, 0); f3v::NetOut o; o.str(l); net_all(V_CHAT, o); } else log_colored(t, 0); return; }
    if (host) {
        if (m.type == V_READY) { if (i.u8() != (N.epoch & 255) || !game) return; q->ready = true; N.sent.clear(); N.state_sig.clear(); const LiveActor* P = player_actor(); f3v::NetOut o; o.f32(P->a.pos[0]).f32(P->a.pos[1]).f32(P->a.pos[2]); N.net.send(m.from, V_PLACE, o); for (const auto& s : N.sticky) { f3v::NetOut e; e.d = s; N.net.send(m.from, V_EVENT, e); }
            for (std::size_t k = 0; k < A.piles.size(); ++k) { const App::Pile& pl = A.piles[k]; f3v::NetOut e; e.u16(static_cast<int>(k)).str(pl.file).str(pl.name).f32(pl.pos[0]).f32(pl.pos[1]).f32(pl.pos[2]).f32(pl.yaw); N.net.send(m.from, V_PILE, e); } for (const auto& [k, v] : A.cont_store) { f3v::NetOut e; e.i32(k).u16(static_cast<int>(v.size())); for (const auto& f : v) e.str(f); N.net.send(m.from, V_BOX, e); } LOGF("rede: %s pronto", q->c.name.c_str()); return; }
        if (!game || !q->ready || !actor(q->actor)) return;
        if (m.type == V_POS) { net_pos_apply(i, m.from); return; }
        if (m.type == V_HIT) {
            const int kind = i.u8(), e = i.i32(), dmg = std::clamp(i.i32(), 0, 500), dt = std::clamp(i.u8(), 0, 7), fl = i.u8(); i.i32(); if (i.bad || q->dead) return; const int ti = kind == 1 ? (e == 0 ? A.player : N.p.count(e) ? N.p[e].actor : -1) : e >= 0 && e < static_cast<int>(A.ent_actor.size()) ? A.ent_actor[static_cast<std::size_t>(e)] : -1; LiveActor* T = actor(ti); LiveActor* R = actor(q->actor); if (!T || !R || T->dead || T == R) return;
            if (!(fl & 8)) { NetActAs as(*q); A.world.notify_attack(kPlayerId, id_of_actor(ti), false, 0); return; } if (dmg < 1) return; NetActAs as(*q); if (T->scripted) T->provoked = true; if ((fl & 4) && ti != A.player && T->remote < 0) add_fatigue(*T, dmg); damage_actor(*T, ti, R, q->actor, dmg, dt, (fl & 1) != 0, (fl & 2) != 0); return; }
        if (m.type == V_HEAL) { const int kind = i.u8(), e = i.i32(), n = std::clamp(i.i32(), 0, 200); if (i.bad) return; if (kind == 1 && e != 0) { f3v::NetOut o; o.u8(1).i32(e).i32(n); if (N.p.count(e)) N.net.send(e, V_HEAL, o); return; } LiveActor* T = kind == 1 ? player_actor() : actor(actor_of_id(kEntBase + e)); if (T && !T->dead) { T->hp = std::min(T->max_hp, T->hp + n); T->fatigue = 0; if (T == player_actor()) update_digits(); } return; }
        if (m.type == V_USE) { const int w = i.u8(), e = i.i32(); const MapData& mp = A.game_map.map(); if (i.bad || e < 0 || e >= static_cast<int>(mp.entities.size())) return; NetActAs as(*q); const std::int32_t id = kEntBase + e; std::int32_t r = 0;
            if (w == NU_USE) use_scripted_entity(e); else if (w == NU_SKILL) { use_security_on(e); for (int k = 0; k < 3; ++k) A.world.update(0.f); } else if (w == NU_DOOR) { if (LiveActor* D = actor(actor_of_id(id)); D && D->a.door) door_act(*D); } else if (w == NU_OPEN || w == NU_CLOSE) { const char* fn = w == NU_OPEN ? "OnOpen" : "OnClose"; if (A.world.has_public(id, fn)) A.world.call(id, fn, {kPlayerId}, r); } else if (w == NU_STEAL) { const int ti = actor_of_id(id); if (LiveActor* T = actor(ti); T && T->creature) { A.world.notify_attack(kPlayerId, id, false, 0); T->provoked = true; } } return; }
        if (m.type == V_TALK) { net_talk_open(*q, i.i32()); return; }
        if (m.type == V_PICK) { const int k = i.u8(); if (!q->ds) return; NetActAs as(*q); if (k == 255) { q->ds.reset(); q->di.reset(); q->talk = -1; } else { if (k < static_cast<int>(q->ds->choices().size())) q->ds->choose(static_cast<std::size_t>(k)); net_talk_send(*q); } return; }
        if (m.type == V_BOX) { const int k = i.i32(); std::vector<std::string> v; for (int n = std::min(i.u16(), 400); n > 0 && !i.bad; --n) v.push_back(net_clean(i.str(), 96)); if (i.bad || k >= static_cast<int>(A.game_map.map().entities.size()) || k < -2 - static_cast<int>(A.piles.size())) return; A.cont_store[k] = v; if (k >= 0) A.looted.insert(k); net_box_changed(k); return; }
        if (m.type == V_DROP) { const std::string f = net_clean(i.str(), 96), n = net_clean(i.str(), 96); float p[4]; for (float& v : p) v = i.f32(); Prototype X; if (!i.bad && read_prototype(A.vfs, f, X)) drop_at(f, n, p, p[3]); return; }
        if (m.type == V_TRAVEL) { const std::string t = net_clean(i.str(), 96); const int en = i.i32(); if (!i.bad && A.vfs.find(t, RT_MAP)) { net_log(q->c.name + " leads the group to another area."); A.next_entry_id = en; A.travel_armed = false; start_loading(t); } return; }
        if (m.type == V_EVENT) { f3v::NetIn c(m.d); if (c.u8() != NE_FX) return; f3v::NetOut o; o.d = m.d; net_all(V_EVENT, o, m.from); net_apply_event(i); return; }
        return;
    }
    if (m.type == V_MAP) { const int ep = i.u8(); const std::string map = net_clean(i.str(), 96); const int en = i.i32(); const bool pvp = i.u8() != 0; const int tm = i.i32(); const std::string st = i.str(); if (i.bad) return; if (!A.vfs.find(map, RT_MAP)) { net_leave(); message("The host is on a map that this demo folder does not have.", 1); return; }
        N.epoch = ep; N.pvp = pvp; N.loaded = -1; if (!A.net_live) { A.net_live = true; A.world.globals.clear(); A.world.journal.clear(); A.notes.clear(); } A.msg_open = false; net_state_apply(st); A.world.time_ms = std::max(0, tm); A.next_entry_id = en; A.travel_armed = false; start_loading(map); return; }
    if (!game) return;
    if (m.type == V_PLACE) { float c[3]; for (float& v : c) v = i.f32(); if (!i.bad) net_place_near(c); }
    else if (m.type == V_FRAME) net_frame_apply(i); else if (m.type == V_PLAYERS) { for (int n = i.u8(); n > 0 && !i.bad; --n) net_pos_apply(i, -1); }
    else if (m.type == V_STATE) { const int tm = i.i32(); const std::string s = i.str(); if (!i.bad) { A.world.time_ms = std::max(0, tm); if (!s.empty()) { net_state_apply(s); if (A.panel == 2) pipboy_update(); } } }
    else if (m.type == V_EVENT) net_apply_event(i);
    else if (m.type == V_HURT) { i.u8(); i.i32(); const int dmg = std::clamp(i.i32(), 0, 999), dt = std::clamp(i.u8(), 0, 7), fl = i.u8(), by = i.i32(); LiveActor* P = player_actor(); if (i.bad || !P || P->dead) return; const int ai = by >= 0 ? actor_of_id(kEntBase + by) : by > -100 && N.p.count(-1 - by) ? N.p[-1 - by].actor : -1; N.applying = true; if (fl & 4) add_fatigue(*P, dmg); damage_actor(*P, A.player, actor(ai), ai, dmg, dt, (fl & 1) != 0, (fl & 2) != 0); N.applying = false; }
    else if (m.type == V_HEAL) { i.u8(); i.i32(); const int n = std::clamp(i.i32(), 0, 200); if (LiveActor* P = player_actor(); P && !P->dead && !i.bad) { P->hp = std::min(P->max_hp, P->hp + n); P->fatigue = 0; const float h[3] = {P->a.pos[0], P->a.pos[1] + 6, P->a.pos[2]}; world_text("+" + std::to_string(n), h, 90, 255, 90); update_digits(); } }
    else if (m.type == V_BOX) { const int k = i.i32(); std::vector<std::string> v; for (int n = std::min(i.u16(), 400); n > 0 && !i.bad; --n) v.push_back(net_clean(i.str(), 96)); if (i.bad) return; A.cont_store[k] = v; N.boxes[k] = v; if (k >= 0) A.looted.insert(k); else if (const std::size_t p = static_cast<std::size_t>(-2 - k); p < A.piles.size()) if (LiveActor* L = actor(A.piles[p].actor)) L->hidden = v.empty(); if (A.cont_open && A.cont_ent == k) { if (v.empty()) close_container(); else refresh_container(); } }
    else if (m.type == V_PILE) { const std::size_t k = static_cast<std::size_t>(i.u16()); const std::string f = net_clean(i.str(), 96), n = net_clean(i.str(), 96); float p[4]; for (float& v : p) v = i.f32(); if (!i.bad && k == A.piles.size() && k < 500) make_pile(f, n, p, p[3]); N.piles = A.piles.size(); }
    else if (m.type == V_TALKS) { const bool on = i.u8() != 0; const int e = i.i32(); if (!on || i.bad) { N.talk_ent = -1; if (A.dlg_open) close_dialog(); return; } const std::string t = net_clean(i.str(), 4000); std::vector<std::string> v; for (int n = i.u8(); n > 0 && !i.bad; --n) v.push_back(net_clean(i.str(), 600)); if (!i.bad) { A.rdlg_text = t; A.rdlg = v; if (!A.dlg_open) dialog_window(e); update_dialog_screen(); } }
}
void net_box_changed(int k) { N.boxes[k] = A.cont_store[k]; f3v::NetOut e; e.i32(k).u16(static_cast<int>(A.cont_store[k].size())); for (const auto& f : A.cont_store[k]) e.str(f); if (net_host()) net_all(V_BOX, e); else N.net.send(0, V_BOX, e); if (k < -1) if (const std::size_t p = static_cast<std::size_t>(-2 - k); p < A.piles.size()) if (LiveActor* L = actor(A.piles[p].actor)) L->hidden = A.cont_store[k].empty(); if (A.cont_open && A.cont_ent == k) { if (A.cont_store[k].empty()) close_container(); else refresh_container(); } }

void net_tick(float dt) {      // uma vez por quadro, em qualquer tela
    const auto st = N.net.state(); if (st == f3v::Net::OFF) return; N.net.update();
    if (N.net.state() == f3v::Net::FAILED) { const std::string e = N.net.error().empty() ? "Connection to the host was lost." : N.net.error(); const bool in = A.net_live; net_leave(); if (in) enter_mainmenu(); message(e, 1); return; }
    if (N.net.state() == f3v::Net::HOST) { for (int id : N.net.joined) { N.p[id] = VbPeer{}; N.p[id].id = id; } N.net.joined.clear(); for (int id : N.net.left) { const auto it = N.p.find(id); if (it == N.p.end()) continue; if (LiveActor* L = actor(it->second.actor)) { L->hidden = true; L->dead = true; L->remote = 99; } net_log(it->second.c.name + " left the game."); N.p.erase(it); f3v::NetOut o; o.str(""); f3v::NetOut g; g.u8(id); net_all(V_GONE, g); } N.net.left.clear(); }
    else { if (N.net.state() == f3v::Net::CLIENT && N.sheet_sig.empty()) net_send_sheet(true); for (auto it = N.p.begin(); it != N.p.end();) { bool on = it->first == 0; for (const auto& w : N.net.peers()) on |= w.id == it->first; if (on) { ++it; continue; } if (LiveActor* L = actor(it->second.actor)) { L->hidden = true; L->dead = true; L->remote = 99; } net_log(it->second.c.name + " left the game."); it = N.p.erase(it); } N.net.joined.clear(); N.net.left.clear(); }
    for (const auto& w : N.net.peers()) if (const auto it = N.p.find(w.id); it != N.p.end()) it->second.ping = w.ping;
    if (A.net_live && N.loaded != N.epoch && A.mode == Mode::Game && A.pending_map.empty() && A.player >= 0) {      // acabou de carregar o mapa
        N.loaded = N.epoch; N.boxes = A.cont_store; N.piles = A.piles.size(); N.dead_at = -1; if (net_client()) { A.world.frozen = true; f3v::NetOut o; o.u8(N.epoch & 255); N.net.send(0, V_READY, o); } LOGF("rede: mapa pronto (%d, %s)", N.epoch, net_host() ? "hospedando" : "cliente"); }
    const bool game = A.net_live && N.loaded == N.epoch && A.pending_map.empty() && A.player >= 0;
    if (game) for (auto& [id, q] : N.p) if (q.have && q.dirty) net_build(q);
    f3v::NetMsg m; int guard = 0; while (guard++ < 2000 && N.net.next(m)) { net_message(m); if (!A.pending_map.empty() || N.net.state() == f3v::Net::OFF) break; }
    if (!A.net_live || N.loaded != N.epoch || !A.pending_map.empty() || A.player < 0) return;
    N.send_t += dt; N.state_t += dt; N.box_t += dt;
    if (N.send_t >= 1.f / 15.f) { N.send_t = 0; net_send_sheet(false); if (net_host()) { net_frame(); f3v::NetOut o; int n = 1; for (const auto& [id, q] : N.p) if (q.ready && q.placed) ++n; o.u8(n); net_me(o); for (const auto& [id, q] : N.p) if (q.ready && q.placed) o.u8(id).u8(q.anim).f32(q.x).f32(q.y).f32(q.z).f32(q.yaw).f32(q.seq).u8((q.loop ? 1 : 0) | (q.dead ? 2 : 0) | 0).u16(q.hp).u16(q.max_hp); net_all(V_PLAYERS, o); N.bytes_out += static_cast<int>(o.d.size()); } else { f3v::NetOut o; net_me(o); N.net.send(0, V_POS, o); } }
    if (net_host() && N.state_t >= 0.5f) { N.state_t = 0; const std::string s = net_state_text(); f3v::NetOut o; o.i32(A.world.time_ms).str(s == N.state_sig ? std::string() : s); N.state_sig = s; net_all(V_STATE, o); }
    if (N.box_t >= 0.1f) { N.box_t = 0; if (net_host()) for (; N.piles < A.piles.size(); ++N.piles) { const App::Pile& pl = A.piles[N.piles]; f3v::NetOut e; e.u16(static_cast<int>(N.piles)).str(pl.file).str(pl.name).f32(pl.pos[0]).f32(pl.pos[1]).f32(pl.pos[2]).f32(pl.yaw); net_all(V_PILE, e); } std::vector<int> ch; for (const auto& [k, v] : A.cont_store) { const auto it = N.boxes.find(k); if (it == N.boxes.end() ? k >= 0 || !v.empty() : it->second != v) ch.push_back(k); } for (int k : ch) net_box_changed(k); }
}
bool net_forward_hit(int, int) { return false; }

// ---- na tela do jogo: nome e vida em cima dos outros, e a lista no canto
void net_draw() {
    if (!A.net_live || A.mode != Mode::Game) return; const std::uint8_t g[4] = {120, 230, 120, 255}, w[4] = {210, 210, 205, 255}, r[4] = {230, 90, 70, 255};
    for (const auto& [id, q] : N.p) { const LiveActor* L = actor(q.actor); if (!L || L->hidden || L->dead) continue; const float h[3] = {L->a.pos[0], L->a.pos[1] + std::max(L->a.height, 5.f) + 1.f, L->a.pos[2]}; float sx, sy, vx, vy; if (!project(h, sx, sy)) continue; A.gl->to_virtual(static_cast<int>(sx), static_cast<int>(sy), vx, vy); A.gl->text("Gothic 821 Condensed BT", 14, vx, vy - 16, cp(L->name), g, 1); const float f = static_cast<float>(L->hp) / static_cast<float>(std::max(1, L->max_hp)); A.gl->rect(vx - 20, vy, vx + 20, vy + 3, 0, 0, 0, 0.7f); A.gl->rect(vx - 20, vy, vx - 20 + 40 * std::clamp(f, 0.f, 1.f), vy + 3, 0.3f, 0.8f, 0.3f, 1); }
    float y = 60; char b[160]; std::snprintf(b, sizeof b, "%s  (%d)%s", net_host() ? "Hosting" : "Network game", static_cast<int>(N.p.size()) + 1, N.pvp ? "  PvP" : ""); A.gl->text("Gothic 821 Condensed BT", 13, 12, y, b, w, 0); y += 16; for (const auto& [id, q] : N.p) { std::snprintf(b, sizeof b, "%s  %d/%d  %s", q.c.name.c_str(), q.hp, q.max_hp, q.dead ? "down" : !q.placed && !q.ready && net_host() ? "loading" : ""); A.gl->text("Gothic 821 Condensed BT", 13, 12, y, cp(b), q.dead ? r : g, 0); y += 15; }
}

// ================================================================ a tela: a pagina Options_Multiplayer.int da demo e so o fundo; o conteudo e nosso
struct MpBtn { float x0, y0, x1, y1; int id; }; std::vector<MpBtn> mp_btn; int mp_focus = -1; std::string mp_server, mp_addr, mp_note; bool mp_save = false; bool mp_init = false; double mp_find = -9; int mp_char = -1; enum { MP_CHAR = 1, MP_NEWCHAR, MP_NAME, MP_PASS, MP_MAX, MP_PVP, MP_FROM, MP_HOST, MP_ADDR, MP_FIND, MP_JOIN, MP_LEAVE, MP_FOUND = 100 };
bool mp_on() { return A.mode == Mode::Options && A.opt_tab == TAB_MULTI; }
std::string* mp_field(int f) { static std::string pw; if (f == MP_NAME) return &mp_server; if (f == MP_ADDR) return &mp_addr; if (f == MP_PASS) return &A.cfg.values["NetPassword"]; (void)pw; return nullptr; }
void mp_draw() {
    if (!mp_init) { mp_init = true; mp_addr = A.cfg.get("NetAddress"); if (A.pc.name.empty()) new_character(); } GuiScreen* s = scr("Options_Multiplayer"); const float ox = (s ? s->offset_x : 0) + 130, oy = (s ? s->offset_y : 0) + 70; mp_btn.clear(); const std::uint8_t g[4] = {0, 235, 0, 255}, d[4] = {110, 150, 100, 255}, y[4] = {240, 220, 90, 255}, r[4] = {240, 100, 80, 255};
    const auto tx = [&](float x, float yy, const std::string& t, const std::uint8_t* c, float px = 15) { A.gl->text("fallouty", px, ox + x, oy + yy, cp(t), c, 0); }; const auto btn = [&](float x, float yy, float w, const std::string& t, int id, bool on = true) { const bool hot = on && A.vx >= ox + x && A.vx < ox + x + w && A.vy >= oy + yy && A.vy < oy + yy + 24; A.gl->rect(ox + x, oy + yy, ox + x + w, oy + yy + 24, hot ? 0.16f : 0.07f, hot ? 0.24f : 0.11f, hot ? 0.12f : 0.06f, 0.95f); A.gl->text("fallouty", 15, ox + x + w * 0.5f, oy + yy + 4, cp(t), on ? g : d, 1); if (on) mp_btn.push_back({ox + x, oy + yy, ox + x + w, oy + yy + 24, id}); };
    const auto field = [&](float x, float yy, float w, int id, bool stars) { std::string t = *mp_field(id); if (stars) t.assign(t.size(), '*'); if (mp_focus == id && std::fmod(A.t, 1.0) < 0.5) t += "|"; A.gl->rect(ox + x, oy + yy, ox + x + w, oy + yy + 24, 0.02f, 0.05f, 0.02f, 0.95f); A.gl->rect(ox + x, oy + yy + 23, ox + x + w, oy + yy + 24, 0, mp_focus == id ? 0.9f : 0.4f, 0, 1); A.gl->text("fallouty", 15, ox + x + 6, oy + yy + 4, t, g, 0); mp_btn.push_back({ox + x, oy + yy, ox + x + w, oy + yy + 24, id}); };
    tx(0, -34, "MULTIPLAYER", y, 20); tx(190, -30, "Van Buren players only. Same F3VB version on both sides.", d, 13); A.gl->rect(ox - 14, oy - 8, ox + 580, oy + 400, 0.02f, 0.03f, 0.02f, 0.88f); const auto st = N.net.state();
    if (A.net_live || st == f3v::Net::JOINING || st == f3v::Net::CLIENT) { tx(0, 0, A.net_live ? net_host() ? "You are hosting this game." : "You are in a network game." : "Connecting...", g); float yy = 30; if (net_host()) { std::string ip; for (const auto& a : f3v::Net::my_ips()) ip += (ip.empty() ? "" : "   ") + a; tx(0, yy, "Your address on this network: " + ip, g); tx(0, yy + 20, "Over the internet: forward TCP port " + std::to_string(static_cast<int>(setting("NetPort", static_cast<float>(f3v::kNetPort)))) + " or use a VPN such as Tailscale.", d, 13); yy += 50; }
        if (A.net_live) { tx(0, yy, A.pc.name + "  (you)", g); yy += 20; for (const auto& [id, q] : N.p) { char b[120]; std::snprintf(b, sizeof b, "%s   HP %d/%d   ping %.0f ms", q.c.name.c_str(), q.hp, q.max_hp, static_cast<double>(q.ping)); tx(0, yy, b, g); yy += 20; } tx(0, yy + 14, "Enter = chat. If you fall, you get back up near another player.", d, 13); } btn(0, 360, 200, A.net_live ? "Leave Game" : "Cancel", MP_LEAVE); return; }
    if (A.options_back == Mode::Game) { tx(0, 0, "Go to the main menu to host or join a game.", g); return; }
    tx(0, 0, "Character", d); btn(110, -4, 260, A.pc.name + (A.pc.ready() ? "" : "  (new)"), MP_CHAR); btn(380, -4, 180, "Create Character", MP_NEWCHAR); { char b[120]; std::snprintf(b, sizeof b, "ST %d  PE %d  EN %d  CH %d  IN %d  AG %d  LK %d", A.pc.special[0], A.pc.special[1], A.pc.special[2], A.pc.special[3], A.pc.special[4], A.pc.special[5], A.pc.special[6]); tx(110, 26, b, d, 13); } tx(0, 48, "Password", d); field(110, 44, 260, MP_PASS, true); tx(380, 48, "(empty = none)", d, 13);
    tx(0, 88, "HOST A GAME", y); tx(0, 116, "Name", d); field(110, 112, 260, MP_NAME, false); btn(0, 146, 180, "Players: " + std::to_string(std::clamp(static_cast<int>(setting("NetPlayers", 4)), 2, 8)), MP_MAX); btn(190, 146, 180, std::string("PvP damage: ") + (N.pvp ? "On" : "Off"), MP_PVP); btn(380, 146, 180, mp_save ? "Start: quicksave" : "Start: new game", MP_FROM); btn(0, 178, 180, "Host Game", MP_HOST);
    tx(0, 224, "JOIN A GAME", y); tx(0, 252, "Address", d); field(110, 248, 260, MP_ADDR, false); btn(380, 248, 180, "Join Game", MP_JOIN); btn(0, 280, 180, "Search LAN", MP_FIND); float yy = 284; int k = 0; for (const auto& f : N.net.found()) { if (k >= 4) break; btn(190, yy - 4, 370, net_clean(f.name, 24) + "  " + std::to_string(f.players) + "/" + std::to_string(f.max) + (f.password ? "  [password]" : "") + "  " + f.ip, MP_FOUND + k); yy += 26; ++k; } if (!k) tx(195, 286, A.t - mp_find < 3 ? "Searching..." : A.t - mp_find < 30 ? "No games found." : "", d, 13); if (!mp_note.empty()) tx(0, 376, mp_note, r, 14);
}
bool mp_click(float x, float y) {
    if (!mp_on()) return false; mp_focus = -1; for (const MpBtn& b : std::vector<MpBtn>(mp_btn)) { if (x < b.x0 || x >= b.x1 || y < b.y0 || y >= b.y1) continue; A.audio.sfx("f3_button_down_01"); mp_note.clear(); std::string e; const auto put = [](const char* k, const std::string& v) { A.cfg.values[k] = v; save_settings(); };
        if (mp_field(b.id)) { mp_focus = b.id;
#if defined(__ANDROID__)
            ::f3v_posix::show_keyboard(true);
#endif
            return true; }
        if (b.id == MP_CHAR) { const auto v = crt_files(); if (v.empty()) mp_note = "No saved characters yet. Create one first."; else { mp_char = (mp_char + 1) % static_cast<int>(v.size()); Character c = A.pc_template; if (load_crt_file(v[static_cast<std::size_t>(mp_char)], c)) { A.pc = c; A.inv_started = false; } } }
        else if (b.id == MP_NEWCHAR) { new_character(); A.net_chargen = true; enter_chargen(false); } else if (b.id == MP_MAX) { const int n = std::clamp(static_cast<int>(setting("NetPlayers", 4)), 2, 8); put("NetPlayers", std::to_string(n >= 8 ? 2 : n + 1)); } else if (b.id == MP_PVP) N.pvp = !N.pvp; else if (b.id == MP_FROM) mp_save = !mp_save;
        else if (b.id == MP_FIND) { N.net.search(f3v::NET_VANBUREN); mp_find = A.t; } else if (b.id == MP_LEAVE) { const bool in = A.net_live; net_leave(); if (in) enter_mainmenu(); }
        else if (b.id >= MP_FOUND) { const auto& f = N.net.found(); if (b.id - MP_FOUND < static_cast<int>(f.size())) mp_addr = f[static_cast<std::size_t>(b.id - MP_FOUND)].ip + ":" + std::to_string(f[static_cast<std::size_t>(b.id - MP_FOUND)].port); }
        else if (b.id == MP_HOST || b.id == MP_JOIN) { if (!A.pc.ready() && !(b.id == MP_HOST && mp_save)) { mp_note = "Create or choose a character first."; return true; } save_settings(); if (b.id == MP_HOST) { N.server = mp_server; const Character c = A.pc; if (!mp_save) { new_character(); A.pc = c; } if (!net_do_host(e, mp_save)) mp_note = e; } else { if (mp_addr.empty()) { mp_note = "Type the address of the host."; return true; } put("NetAddress", mp_addr); const Character c = A.pc; new_character(); A.pc = c; if (!net_do_join(mp_addr, e)) mp_note = e; } } return true; } return false;
}
bool mp_key(unsigned k) { if (!mp_on()) return false; std::string* f = mp_field(mp_focus); if (!f) return false; if (k == VK_BACK) { if (!f->empty()) f->pop_back(); return true; } if (k == VK_RETURN || k == VK_ESCAPE) { mp_focus = -1; return true; } if (k == VK_TAB) { mp_focus = mp_focus == MP_PASS ? MP_NAME : mp_focus == MP_NAME ? MP_ADDR : MP_PASS; return true; } return k >= 32; }
bool mp_char_in(unsigned c) { if (!mp_on()) return false; std::string* f = mp_field(mp_focus); if (!f) return false; if (c >= 32 && c < 127 && f->size() < 40) f->push_back(static_cast<char>(c)); return true; }

// ================================================================ teste com dois programas: --vb-rede host | --vb-rede <ip>
// O cliente faz de tudo e confere o que VOLTOU de quem hospeda (vida do alvo, porta, monte, conversa, dano, viagem). Sem ninguem no teclado.
struct NetTest { int step = 0, sub = 0, ok = 0, bad = 0; double t0 = 0; int foe = -1, hp = 0, door = -1; float x = 0, z = 0; bool shot = false; } nt;
void nt_say(bool ok, const std::string& w) { (ok ? nt.ok : nt.bad)++; LOGF("VBREDE %s %s", ok ? "ok" : "FALHA", w.c_str()); std::printf("VBREDE %s %s\n", ok ? "ok" : "FALHA", w.c_str()); std::fflush(stdout); }
void nt_next() { ++nt.step; nt.sub = 0; nt.t0 = A.t; }
void nt_jump(float x, float z, float y0) { LiveActor* P = player_actor(); float y; for (int k = 0; k < 32; ++k) { const float a = static_cast<float>(k) * 0.8f, r = 2.f + 0.3f * static_cast<float>(k), px = x + std::cos(a) * r, pz = z + std::sin(a) * r; if (!A.ground.blocked(px, pz) && A.ground.height(px, pz, y0 + 2.f, y)) { P->path.clear(); P->a.pos[0] = px; P->a.pos[1] = y; P->a.pos[2] = pz; break; } } A.cam.tx = P->a.pos[0]; A.cam.ty = P->a.pos[1]; A.cam.tz = P->a.pos[2]; }
void net_test_screens() {      // --vb-rede telas: uma foto de cada tela nova, sozinho
    const double t = A.t - nt.t0; if (nt.step == 0) { if (A.mode == Mode::Video) { video_skip(); return; } if (A.mode != Mode::MainMenu) return; open_options(TAB_MULTI, Mode::MainMenu); mp_find = A.t; nt_next(); return; }
    LiveActor* P = player_actor(); static const char* wx[] = {"FX_WeatherRainNormal_01.veg", "demo_rain.veg", "demo_snow.veg", "FX_WeatherRainAcid_01.veg"};
    if (nt.step == 1 && t > 1) { A.net_shot = "vb_rede_menu"; nt_next(); } else if (nt.step == 2 && t > 0.5) { new_character(); A.pc.points = 0; A.pc.tags = {1, 2, 3}; std::string e; const bool ok = net_do_host(e, false); nt_say(ok, "hospedar " + e); nt_next(); }
    else if (nt.step == 3 && A.mode == Mode::Game && P && A.pending_map.empty() && t > 4) { open_options(TAB_MULTI, Mode::Game); nt_next(); } else if (nt.step == 4 && t > 1) { A.net_shot = "vb_rede_hospedando"; nt_next(); } else if (nt.step == 5 && t > 0.5) { open_options(TAB_GAME, Mode::Game); nt_next(); } else if (nt.step == 6 && t > 0.5) { A.net_shot = "vb_opcoes_jogo"; nt_next(); }
    else if (nt.step == 7 && t > 0.5) { A.mode = Mode::Game; A.panel = 2; A.pip_mode = 1; A.pip_rest = 3; pipboy_update(); nt_next(); } else if (nt.step == 8 && t > 0.5) { A.net_shot = "vb_descanso"; nt_next(); }
    else if (nt.step == 9 && t > 0.5) { A.pip_mode = 3; A.pip_area = 0; A.pip_map = 0; A.note_at[0] = P->a.pos[0] + 8; A.note_at[1] = P->a.pos[2] + 6; A.note_text = "Supplies here"; A.note_edit = -2; note_ok(); note_open(0); nt_next(); } else if (nt.step == 10 && t > 0.5) { A.net_shot = "vb_notas"; nt_next(); }
    else if (nt.step == 11 && t > 0.5) { A.note_edit = -1; A.panel = 0; net_leave(); if (nt.sub < 4) { static int id = 0, wind = 0; if (id) A.vfx.stop(id); if (nt.sub == 1 && !wind) wind = A.vfx.start("demo_wind.veg", 0, 0, 0, 0, false, "weather"); id = A.vfx.start(wx[nt.sub], 0, 0, 0, 0, false, "weather"); } nt.step = 12; nt.t0 = A.t; } else if (nt.step == 12 && t > 3) { A.net_shot = "vb_clima_" + std::to_string(nt.sub); nt.step = 13; nt.t0 = A.t; } else if (nt.step == 13 && t > 0.5) { if (++nt.sub < 4) { nt.step = 11; } else nt.step = 14; nt.t0 = A.t; }
    else if (nt.step == 14) { add_item("WeaponsGrenade_Frag.WEA"); A.equip[EQ_HAND1] = static_cast<int>(A.inv.size()) - 1; apply_player_weapon(); A.cfg.values["CombatMode"] = "0"; for (std::size_t i = 0; i < A.game_actors.size(); ++i) { LiveActor& L = *A.game_actors[i]; if (L.creature && L.hostile && !L.dead && !L.hidden && L.a.entity >= 0) { nt_jump(L.a.pos[0] + 7, L.a.pos[2] + 7, L.a.pos[1]); nt.foe = static_cast<int>(i); P->target = nt.foe; break; } } nt_next(); }
    else if (nt.step == 15 && t > 1.2) { A.net_shot = "vb_turnos"; nt_next(); } else if (nt.step == 16 && (!A.throws.empty() || t > 15)) { A.net_shot = "vb_granada"; nt_next(); } else if (nt.step == 17 && (A.throws.empty() || t > 5)) { nt_next(); } else if (nt.step == 18 && t > 0.25) { A.net_shot = "vb_explosao"; nt_next(); } else if (nt.step == 19 && t > 1) { A.net_test.clear(); PostQuitMessage(0); }
}
void net_test_tick() {
    if (A.net_test == "telas") { net_test_screens(); return; }
    if (A.net_test.empty()) return; const bool host = A.net_test == "host"; const double t = A.t - nt.t0; LiveActor* P = player_actor();
    if (nt.step == 0) { if (A.mode != Mode::MainMenu) { if (A.mode == Mode::Video) video_skip(); return; } new_character(); A.pc.name = host ? "Hosty" : "Guest"; A.pc.points = 0; A.pc.tags = {1, 2, 3}; A.pc.female = !host; std::string e; const bool ok = host ? net_do_host(e, false) : net_do_join(A.net_test, e); nt_say(ok, std::string(host ? "hospedar " : "entrar ") + e); nt_next(); return; }
    if (A.msg_open && !A.net_live) { nt_say(host, "a conexao caiu: " + N.net.error()); A.net_test.clear(); PostQuitMessage(nt.bad != 0); return; }
    if (host && nt.step >= 4 && nt.step < 90 && N.p.empty()) { nt_say(nt.step == 5, "o outro saiu"); nt.step = 90; }
    const bool game = A.net_live && N.loaded == N.epoch && A.pending_map.empty() && P && !N.p.empty() && actor(N.p.begin()->second.actor) && N.p.begin()->second.placed; if (!game && nt.step < 90) { if (t > 240 && nt.step == 1) { nt_say(false, "ninguem apareceu"); nt.step = 90; } return; }
    const VbPeer* q = N.p.empty() ? nullptr : &N.p.begin()->second; const auto shot = [&](const char* n) { A.net_shot = n; };
    if (host) {      // quem hospeda so olha; termina quando o outro sai
        if (nt.step == 1) { nt_say(true, "jogador " + q->c.name + " no mapa " + A.game_map.map().name); nt.x = q->x; nt.z = q->z; nt_next(); } else if (nt.step == 2) { if (std::hypot(q->x - nt.x, q->z - nt.z) > 5.f) { nt_say(true, "vi o outro andar"); nt_next(); } }
        else if (nt.step == 3) { if (t > 1 && !nt.shot) { nt.shot = true; A.cam.tx = q->x; A.cam.tz = q->z; } if (t > 1.5) { shot("rede_host"); nt_next(); } } else if (nt.step == 4 && A.game_map.map().name.find("ault") != std::string::npos) { nt_say(q->ready, "viagem do grupo: " + A.game_map.map().name); nt_next(); } else if (nt.step == 5 && t > 400) nt.step = 90;
        if (t > 500) { nt_say(false, "passo " + std::to_string(nt.step) + " demorou"); nt.step = 90; } if (nt.step < 90) return; }
    switch (nt.step) {
        case 1: nt_say(dist2d(*P, *actor(q->actor)) < 25.f, "nasci perto de " + q->c.name); go_to(*P, P->a.pos[0] + 9, P->a.pos[2]); nt.x = P->a.pos[0]; nt.z = P->a.pos[2]; net_say("hello"); nt_next(); break;
        case 2: if (t < 4) break; nt_say(std::hypot(P->a.pos[0] - nt.x, P->a.pos[2] - nt.z) > 3, "andei"); { nt.foe = -1; float bd = 1e9f; for (std::size_t i = 0; i < A.game_actors.size(); ++i) { const LiveActor& L = *A.game_actors[i]; if (L.creature && !L.dead && !L.hidden && L.remote < 0 && static_cast<int>(i) != A.player && L.a.entity >= 0 && L.hp > 8 && !entity_has_dialogue(L.a.entity)) { const float d = dist2d(*P, L); if (d < bd) { bd = d; nt.foe = static_cast<int>(i); } } } } if (LiveActor* T = actor(nt.foe)) { nt.hp = T->hp; nt_jump(T->a.pos[0], T->a.pos[2], T->a.pos[1]); LOGF("VBREDE alvo %s vida %d", T->name.c_str(), T->hp); } nt_next(); break;
        case 3: { LiveActor* T = actor(nt.foe); if (!T) { nt_say(false, "sem alvo"); nt_next(); break; } if (P->target < 0 && !P->dead) P->target = nt.foe; P->hp = std::max(P->hp, 60); if (T->hp < nt.hp || T->dead) { nt_say(true, "o dano voltou de quem hospeda: " + T->name + " " + std::to_string(nt.hp) + " -> " + std::to_string(T->hp)); shot("rede_cliente"); nt_next(); } else if (t > 60) { nt_say(false, "nenhum golpe valeu em " + T->name); nt_next(); } break; }
        case 4: if (nt.sub == 0) { nt.hp = P->hp; nt.sub = 1; P->target = -1; float bd = 1e9f; int foe = -1; for (std::size_t i = 0; i < A.game_actors.size(); ++i) { const LiveActor& L = *A.game_actors[i]; if (L.creature && L.hostile && !L.dead && !L.hidden && L.remote < 0 && L.a.entity >= 0 && dist2d(*P, L) < bd) { bd = dist2d(*P, L); foe = static_cast<int>(i); } } if (LiveActor* T = actor(foe)) { nt_jump(T->a.pos[0], T->a.pos[2], T->a.pos[1]); LOGF("VBREDE inimigo %s", T->name.c_str()); } } if (P->hp < nt.hp) { nt_say(true, "o inimigo revidou no cliente: vida " + std::to_string(nt.hp) + " -> " + std::to_string(P->hp)); P->target = -1; nt_next(); } else { nt.hp = std::max(nt.hp, P->hp); if (t > 45) { nt_say(false, "ninguem me atacou"); nt_next(); } } break;
        case 5: if (nt.sub == 0) { nt.sub = static_cast<int>(A.piles.size()) + 1; add_item("KitsTool_Kit.ITM"); if (A.inv.empty()) { nt_say(false, "sem item"); nt_next(); break; } const App::Item it = A.inv.back(); A.inv.pop_back(); for (int& e : A.equip) if (e >= static_cast<int>(A.inv.size())) e = -1; drop_to_world(it.file, it.name); } if (static_cast<int>(A.piles.size()) >= nt.sub && !A.cont_store[-1 - static_cast<int>(A.piles.size())].empty()) { nt_say(true, "larguei um item e o monte apareceu"); A.cont_ent = -1 - static_cast<int>(A.piles.size()); const std::size_t n = A.inv.size(); take_from_container(0); nt_say(A.inv.size() == n + 1, "peguei de volta"); nt_next(); } else if (t > 8) { nt_say(false, "o monte nao veio"); nt_next(); } break;
        case 6: if (nt.sub == 0) { nt.sub = 1; int e = -1; const MapData& m = A.game_map.map(); for (std::size_t i = 0; i < m.entities.size(); ++i) if (m.entities[i].instance.find("Armstrong") != std::string::npos) { e = static_cast<int>(i); break; } if (e < 0) { nt_say(false, "sem Armstrong"); nt_next(); break; } open_dialog(e); } if (A.dlg_open && !A.rdlg.empty()) { nt_say(true, "conversa pela rede: " + std::to_string(A.rdlg.size()) + " respostas: " + A.rdlg_text.substr(0, 60)); shot("rede_conversa"); nt.hp = static_cast<int>(A.rdlg.size()); dialog_choose(0); nt_next(); } else if (t > 8) { nt_say(false, "a conversa nao abriu"); nt_next(); } break;
        case 7: if (t < 2) break; nt_say(!A.dlg_open || !A.rdlg.empty(), std::string("resposta escolhida: ") + (A.dlg_open ? "continua" : "terminou")); if (A.dlg_open) close_dialog(); nt_next(); break;
        case 8: if (nt.sub == 0) { nt.sub = 1; damage_actor(*P, A.player, nullptr, -1, 900, 4, false, false); nt_say(P->dead, "cai"); } if (nt.sub == 1 && t > 1 && !P->dead) { nt_say(P->hp > 0, "levantei com " + std::to_string(P->hp) + " de vida"); nt_next(); } else if (t > 12) { nt_say(false, "nao levantei"); nt_next(); } break;
        case 9: nt_say(!A.world.globals.empty(), std::to_string(A.world.globals.size()) + " globais, " + std::to_string(A.world.journal.size()) + " tarefas, relogio " + std::to_string(A.world.time_ms / 1000) + " s"); { std::string to; int en = -1; for (const MapTrigger& g : A.game_map.map().triggers) if (g.kind == 2 && A.vfs.find(g.target, RT_MAP)) { to = g.target; en = g.entry; } if (to.empty()) { nt_say(false, "mapa sem viagem"); nt_next(); break; } net_travel(to, en); LOGF("VBREDE viagem para %s", to.c_str()); } nt_next(); break;
        case 10: if (A.game_map.map().name.find("ault") == std::string::npos) { if (t > 120) { nt_say(false, "a viagem nao aconteceu"); nt_next(); } break; } nt_say(true, "viagem do grupo: " + A.game_map.map().name); { nt.door = -1; for (std::size_t i = 0; i < A.game_actors.size(); ++i) { const LiveActor& L = *A.game_actors[i]; if (L.a.door && L.a.has(AN_OPEN) && !L.a.door_open && !A.world.locked(kEntBase + L.a.entity) && !(A.world.by_map(L.a.entity) && A.world.by_map(L.a.entity)->si)) { nt.door = static_cast<int>(i); break; } } } nt_next(); break;
        case 11: { LiveActor* D = actor(nt.door); if (!D) { nt_say(true, "sem porta livre neste mapa"); nt_next(); break; } if (nt.sub == 0 && t > 2) { nt.sub = 1; net_use(NU_DOOR, D->a.entity); } if (D->a.door_open) { nt_say(true, "porta aberta pela rede"); shot("rede_vault"); nt_next(); } else if (t > 12) { nt_say(false, "a porta nao abriu"); nt_next(); } break; }
        default: if (t > 1.5 || nt.step >= 90) { LOGF("VBREDE fim: %d ok, %d falhas", nt.ok, nt.bad); std::printf("VBREDE fim: %d ok, %d falhas\n", nt.ok, nt.bad); std::fflush(stdout); net_leave(); A.net_test.clear(); PostQuitMessage(nt.bad != 0); } break;
    }
}
