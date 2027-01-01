// v24.3: Van Buren: o que as regras de vb_rules.* fazem no jogo (incluido por game_main.cpp). Combate por turnos opcional (Combat Mode da tela de
// opcoes), arremesso e explosao, cansaco, descanso do Pip-Boy, Medic e Steal, e os botoes giratorios da aba Game, que ate o v24.2 nao faziam nada.
int world_minutes() { return (13 * 3600 + 13 * 60 + 13 + A.world.time_ms / 1000) / 60; }
int world_hour() { return world_minutes() / 60 % 24; }
int opt_int(const char* k, int d, int n) { return std::clamp(static_cast<int>(setting(k, static_cast<float>(d)) + 0.5f), 0, n - 1); }
vb::Options vb_opt() { vb::Options o; o.game_difficulty = 1 + opt_int("GameDifficulty", 0, 3); o.combat_difficulty = 1 + opt_int("CombatDifficulty", 0, 3); return o; }
vb::Attack player_attack() {
    vb::Attack a; const App::Item* w = eq(EQ_HAND1); const LiveActor* P = player_actor(); const ModeView* m = current_mode();
    if (!w || w->P.kind != "WEA") { a.unarmed = true; return a; } a.thrown = vb::is_thrown(w->file); a.melee = !a.thrown && P && P->a.melee; a.firearm = !a.thrown && !a.melee; a.two_handed = P && vb::two_handed(P->a.weapon_class); if (m) { a.mode_acc = m->acc; a.targeted = m->targeted; } return a;
}
int skill_now(int skill) { return vb::skill_check(A.pc, skill, world_hour(), vb_opt()); }
// ---- derrubar (golpe forte, critico, cansaco)
bool knock_down(LiveActor& T, float extra) {
    const float now = static_cast<float>(A.t); if (now < T.down_until || !T.a.has(AN_KNOCK) || !T.a.has(AN_PRONE_IDLE) || !T.a.has(AN_GETUP)) return false;
    T.path.clear(); T.hit_at = -1; T.one_shot = false; T.a.play_then(AN_KNOCK, AN_PRONE_IDLE, now, true); T.getup_at = now + T.a.anim_length(AN_KNOCK) + 1.4f + extra; T.down_until = T.getup_at + T.a.anim_length(AN_GETUP); return true;
}
// ---- cansaco (mostrador FATIGUE): soco, coronhada e choque cansam; passou da vida, desmaia. HIPOTESE: quanto e por quanto tempo
void add_fatigue(LiveActor& T, int n) { if (!net_owns(T)) return; if (T.breakable || T.dead) return; T.fatigue += static_cast<float>(n); if (T.fatigue >= static_cast<float>(std::max(1, T.hp)) && knock_down(T, 3.5f)) { T.fatigue *= 0.5f; LOGF("cansaco: %s desmaiou", T.name.c_str()); } }

// ------------------------------------------------------------------------------------------------ turnos (Combat Mode = Turn Based)
// Ordem pela Combat Sequence (a do jogador, com os tracos; a dos outros, 2 x PE do prototipo). Cada um gasta os pontos de acao da ficha.
// HIPOTESE: andar custa 1 AP a cada 2 unidades; o turno dos outros para em 7 s se nada acontecer.
bool tb_mode() { const int m = opt_int("CombatMode", 1, 3); return m == 0 || (m == 2 && A.tb_asked == 1); }
int tb_seq(int i) { return i == A.player ? vb::sequence(A.pc) : 2 * actor(i)->special[1]; }
bool tb_foe(const LiveActor& L) { return L.creature && !L.dead && !L.hidden && L.hostile; }
void tb_end() { if (!A.tb_on) return; A.tb_on = false; A.tb_order.clear(); A.ap = A.ap_max; A.tb_asked = 0; log_line("Combat ended."); }
void tb_next();
void tb_begin() {
    if (A.tb_on || !tb_mode() || A.player < 0 || A.net_live) return; A.tb_on = true; A.tb_round = 0; A.tb_order.clear(); A.tb_at = 0; A.tb_quiet = 0; if (LiveActor* P = player_actor()) P->path.clear(); log_line("Turn based combat."); tb_next();
}
void tb_fill() {
    ++A.tb_round; A.tb_order.clear(); A.tb_at = 0; const LiveActor* P = player_actor(); bool foe = false;
    for (std::size_t i = 0; i < A.game_actors.size(); ++i) { LiveActor& L = *A.game_actors[i]; if (!L.creature || L.dead || L.hidden) continue; const int k = static_cast<int>(i); const bool near_p = P && dist2d(L, *P) < 90.f; if (k != A.player && !(near_p && (L.hostile || L.target >= 0))) continue; if (tb_foe(L) && near_p) foe = true; L.ap = k == A.player ? A.ap_max : static_cast<float>(20 + L.special[5]); A.tb_order.push_back(k); }
    std::stable_sort(A.tb_order.begin(), A.tb_order.end(), [](int a, int b) { return tb_seq(a) > tb_seq(b); }); A.ap = A.ap_max; A.tb_quiet = foe ? 0 : A.tb_quiet + 1;
}
void tb_next() {
    if (A.tb_order.empty() || ++A.tb_at >= static_cast<int>(A.tb_order.size())) { tb_fill(); if (A.tb_quiet >= 1 || A.tb_order.size() < 2) { tb_end(); return; } } A.tb_t0 = A.t; A.tb_px = 1e9f; const int c = A.tb_order[static_cast<std::size_t>(A.tb_at)]; if (LiveActor* L = actor(c)) { L->cooldown = std::min(L->cooldown, 0.f); L->swing_tb = L->swings; }
}
int tb_who() { return A.tb_on && A.tb_at < static_cast<int>(A.tb_order.size()) ? A.tb_order[static_cast<std::size_t>(A.tb_at)] : -1; }
void tb_end_turn() { if (tb_who() == A.player) { if (LiveActor* P = player_actor()) { P->path.clear(); P->target = -1; } A.audio.sfx("f3_button_down_01"); tb_next(); } }
// pode agir agora? (fora dos turnos, sempre)
bool tb_may(int i) { return !A.tb_on || tb_who() == i; }
void tb_spend(int i, float n) { if (!A.tb_on) return; if (i == A.player) A.ap = std::max(0.f, A.ap - n); else if (LiveActor* L = actor(i)) L->ap = std::max(0.f, L->ap - n); }
void tb_tick() {
    if (!A.tb_on) { if (!tb_mode() && opt_int("CombatMode", 1, 3) != 2) return; const LiveActor* P = player_actor(); if (!P || P->dead) return; bool on = false; for (std::size_t i = 0; i < A.game_actors.size(); ++i) { const LiveActor& L = *A.game_actors[i]; if (static_cast<int>(i) != A.player && tb_foe(L) && L.target == A.player && dist2d(L, *P) < 80.f) on = true; } if (const LiveActor* T = actor(P->target); T && P->swings > A.tb_seen_swings && T->creature) on = true; A.tb_seen_swings = P->swings;
        if (on && opt_int("CombatMode", 1, 3) == 2 && A.tb_asked == 0 && !A.msg_open) { A.tb_asked = 2; message("Fight this battle in turn based mode?", 2, [](int r) { A.tb_asked = r == 1 ? 1 : 2; }); return; } if (!on && opt_int("CombatMode", 1, 3) == 2 && A.tb_asked == 2 && !A.msg_open) { bool foe = false; for (const auto& L : A.game_actors) foe |= tb_foe(*L) && L->target >= 0; if (!foe) A.tb_asked = 0; } if (on) tb_begin(); return; }
    if (!tb_mode() || !player_actor() || player_actor()->dead) { tb_end(); return; }
    const int c = tb_who(); LiveActor* L = actor(c); const float now = static_cast<float>(A.t); if (!L || L->dead || L->hidden) { tb_next(); return; }
    for (const auto& q : A.game_actors) if (q->hit_at >= 0 || (q->creature && !q->dead && q->a.cur_anim == AN_ATTACK && !q->a.anim_done(now))) return; if (!A.throws.empty()) return;      // espera o golpe e a granada
    if (c == A.player) { if (A.ap < 1.f && L->path.empty()) tb_next(); return; }
    const float sp = 0.5f + setting("CombatSpeed", 0.6f) * 1.5f; const LiveActor* T = actor(L->target); const bool idle_now = L->path.empty() && now > L->down_until;
    const bool broke = L->ap < std::max(1.f, L->attack_ap) && idle_now; if (broke || (!T && A.t - A.tb_t0 > 0.7 / sp && idle_now) || A.t - A.tb_t0 > 7.0) { L->path.clear(); tb_next(); }
}
void draw_turns() {
    if (!A.tb_on) return; const int c = tb_who(); const LiveActor* L = actor(c); if (!L) return; const std::uint8_t g[4] = {255, 220, 120, 255}, w[4] = {210, 210, 210, 255}; char b[160];
    A.gl->rect(372, 6, 652, 52, 0.05f, 0.05f, 0.04f, 0.82f); if (c == A.player) { std::snprintf(b, sizeof b, "YOUR TURN   AP %d / %d", static_cast<int>(A.ap), static_cast<int>(A.ap_max)); A.gl->text("Arial", 18, 512, 8, b, g, 1); A.gl->text("Arial", 13, 512, 32, "Enter or click here: end turn", w, 1); } else { std::snprintf(b, sizeof b, "%s", L->name.c_str()); A.gl->text("Arial", 18, 512, 16, b, w, 1); }
}
bool turns_click(float x, float y) { if (!A.tb_on || x < 372 || x > 652 || y < 6 || y > 52) return false; tb_end_turn(); return true; }

// ------------------------------------------------------------------------------------------------ arremesso e explosao
void hit(LiveActor& att, int ti);
void explode_at(const float p[3], const vb::Blast& b, int lo, int hi, int ai) {
    if (A.vfx_on) { const char* f = b.fx == "plasma" ? "FX_ExplosionPlasmaMedium_01.veg" : b.fx == "bio" ? "FX_ExplosionGreenVaporLarge_01.veg" : b.fx == "emp" ? "FX_SparkShowerLarge_01.veg" : b.fx == "dynamite" ? "FX_ExplosionNormalLarge_01.veg" : "FX_ExplosionNormalMedium_01.veg"; A.vfx.start(f, p[0], p[1] + 0.4f, p[2], 0, false, "boom"); net_fx(f, p, 0); }
    LiveActor* att = actor(ai); for (std::size_t i = 0; i < A.game_actors.size(); ++i) {
        LiveActor& T = *A.game_actors[i]; if ((!T.creature && !T.breakable) || T.dead || T.hidden) continue; const float d = std::hypot(T.a.pos[0] - p[0], T.a.pos[2] - p[2]); if (d > b.radius) continue; const bool machine = T.a.model.find("yeBot") != std::string::npos || T.a.model.find("yebot") != std::string::npos; if (b.fx == "emp" && !machine) continue; if (b.fx == "bio" && (machine || T.breakable)) continue;
        const int dmg = std::max(1, static_cast<int>(static_cast<float>(rnd(lo, hi)) * (1.f - 0.6f * d / b.radius))); if (static_cast<int>(i) != A.player && T.scripted) T.provoked = T.provoked || ai == A.player; damage_actor(T, static_cast<int>(i), att, ai, dmg, b.type, false, b.radius > 11 && d < b.radius * 0.5f);
    }
}
bool player_throws() { const App::Item* w = eq(EQ_HAND1); return w && w->P.kind == "WEA" && vb::is_thrown(w->file); }
// solta o que esta na mao: a peca voa ate o alvo (errou = cai perto) e some da mochila
void throw_item(LiveActor& L, int ti, bool on, const vb::Critical& cr) {
    const int slot = A.equip[EQ_HAND1]; if (slot < 0 || slot >= static_cast<int>(A.inv.size())) return; const App::Item it = A.inv[static_cast<std::size_t>(slot)]; const LiveActor* T = actor(ti); App::Throw t; t.file = it.file; t.name = it.name; t.owner = A.player; t.target = on ? ti : -1; t.lo = std::max(1, L.dmg_min); t.hi = std::max(t.lo, L.dmg_max); t.crit = cr.on ? cr.damage : 100; for (int k = 0; k < 3; ++k) { t.from[k] = L.a.pos[k]; t.to[k] = T ? T->a.pos[k] : L.a.pos[k]; } t.from[1] += 5.f; if (!on) { t.to[0] += static_cast<float>(rnd(-40, 40)) * 0.1f; t.to[2] += static_cast<float>(rnd(-40, 40)) * 0.1f; float gy; if (A.ground.top(t.to[0], t.to[2], gy)) t.to[1] = gy; }
    t.t0 = static_cast<float>(A.t); t.dur = std::clamp(std::hypot(t.to[0] - t.from[0], t.to[2] - t.from[2]) / 28.f, 0.25f, 1.4f); MapEntity pe; pe.prototype = it.file; pe.kind = "WEA"; pe.name = "Throw"; pe.pos = {t.from[0], t.from[1], t.from[2]}; auto la = std::make_unique<LiveActor>(); std::string err; if (build_actor(A.vfs, pe, la->a, err)) { actor_gl_upload(la->a, la->g, A.aniso); la->name = it.name; t.actor = static_cast<int>(A.game_actors.size()); A.game_actors.push_back(std::move(la)); } A.throws.push_back(t);
    A.inv.erase(A.inv.begin() + slot); for (int& e : A.equip) { if (e == slot) e = -1; else if (e > slot) --e; } for (std::size_t i = 0; i < A.inv.size(); ++i) if (A.inv[i].file == it.file && static_cast<int>(i) != A.equip[EQ_HAND2]) { A.equip[EQ_HAND1] = static_cast<int>(i); break; } refresh_inventory(); A.throw_refresh = true; LOGF("arremesso: %s (%s)", it.name.c_str(), on ? "no alvo" : "errou");
}
void throws_tick() {
    const float now = static_cast<float>(A.t); for (std::size_t i = 0; i < A.throws.size();) { App::Throw t = A.throws[i]; const float k = std::clamp((now - t.t0) / t.dur, 0.f, 1.f); if (LiveActor* L = actor(t.actor)) { for (int c = 0; c < 3; ++c) L->a.pos[c] = t.from[c] + (t.to[c] - t.from[c]) * k; L->a.pos[1] += std::sin(k * kPi) * 4.f; L->a.yaw = now * 9.f; } if (k < 1.f) { ++i; continue; }
        A.throws.erase(A.throws.begin() + static_cast<std::ptrdiff_t>(i)); if (LiveActor* L = actor(t.actor)) L->hidden = true; const vb::Blast b = vb::blast_of(t.file); if (b.radius > 0) { explode_at(t.to, b, t.lo * t.crit / 100, t.hi * t.crit / 100, t.owner); continue; }
        if (LiveActor* T = actor(t.target); T && !T->dead) damage_actor(*T, t.target, actor(t.owner), t.owner, rnd(t.lo, t.hi) * t.crit / 100, 4, false, false); if (lower_ascii(t.file).find("flare") == std::string::npos) { const auto keep = A.inv.size(); (void)keep; LiveActor* P = player_actor(); if (P) { float sv[3] = {P->a.pos[0], P->a.pos[1], P->a.pos[2]}; const float yw = P->a.yaw; P->a.pos[0] = t.to[0]; P->a.pos[1] = t.to[1]; P->a.pos[2] = t.to[2]; drop_to_world(t.file, t.name); for (int c = 0; c < 3; ++c) P->a.pos[c] = sv[c]; P->a.yaw = yw; } } }      // faca, pedra: fica no chao para pegar de volta
}
// ---- descanso do Pip-Boy (as 14 opcoes do original)
int rest_minutes(int k) {
    static const int m[8] = {10, 30, 60, 120, 180, 240, 300, 360}; if (k >= 0 && k < 8) return m[k]; const int now = world_minutes() % 1440; const auto until = [&](int h) { const int d = h * 60 - now; return d > 0 ? d : d + 1440; }; const LiveActor* P = player_actor();
    if (k == 8) return until(6); if (k == 9) return until(12); if (k == 10) return until(22); if (k == 11) return until(24); if (k == 12 || k == 13) return P ? vb::minutes_to_heal(A.pc, P->hp, P->max_hp) : 0; return 0;
}
bool rest_danger() { const LiveActor* P = player_actor(); if (!P) return true; if (A.tb_on) return true; for (const auto& L : A.game_actors) if (tb_foe(*L) && L.get() != P && (L->target == A.player || dist2d(*L, *P) < 35.f)) return true; return false; }
void rest_now(int k) {
    if (A.net_live) { say("You can't rest in a network game.", 2.5); return; }
    LiveActor* P = player_actor(); if (!P || P->dead) return; const int m = rest_minutes(k); if (m <= 0) { say("You are already healthy.", 2.5); return; } if (rest_danger()) { const std::string t = "You can't rest with enemies nearby."; say(t, 3); log_colored(t, 2); return; }
    const int was = P->hp; A.world.time_ms += m * 60000; P->hp = std::min(P->max_hp, P->hp + vb::rest_heal(A.pc, m)); P->fatigue = 0; for (auto& L : A.game_actors) if (L->creature && !L->dead && L.get() != P) { L->hp = std::min(L->max_hp, L->hp + 5 * m / 60); L->fatigue = 0; } A.rest_fade = A.t; A.pip_rest = -1; update_digits(); pipboy_update(); char b[96]; std::snprintf(b, sizeof b, "You rest for %d:%02d and recover %d hit points.", m / 60, m % 60, P->hp - was); log_line(b); LOGF("descanso: %d min, vida %d -> %d, agora %02d:%02d", m, was, P->hp, world_hour(), world_minutes() % 60);
}
void draw_rest_fade() { const double k = A.t - A.rest_fade; if (k < 0 || k > 1.6) return; const float a = k < 0.5 ? 1.f : 1.f - static_cast<float>((k - 0.5) / 1.1); A.gl->rect(-2000, -2000, 4000, 4000, 0, 0, 0, a); }

// ------------------------------------------------------------------------------------------------ Medic e Steal em gente (as outras pericias ja passam pelos scripts)
bool kit_in_hand(const char* key) { for (int s : {EQ_HAND1, EQ_HAND2}) if (const App::Item* i = eq(s)) if (i->file.find(key) != std::string::npos) return true; return false; }
bool use_medic(LiveActor& T, bool self) {
    if (!kit_in_hand("First_Aid_Kit")) { const std::string t = stf1(847); say(t, 3.5); log_colored(t, 2); return false; } if (T.hp >= T.max_hp && T.fatigue < 1) { say(self ? "You are already healthy." : T.name + " is already healthy.", 2.5); return false; } if (A.t < A.medic_next) { say("You need a moment before trying again.", 2); return false; } A.medic_next = A.t + 6;
    if (LiveActor* P = player_actor(); P && P->a.has(AN_USE)) P->a.play(AN_USE, static_cast<float>(A.t), false); const int sk = std::clamp(skill_now(8) / 2 + 30, 5, 95); if (rnd(1, 100) > sk) { log_line("You fail to do any healing."); return true; }
    const int n = std::min(T.max_hp - T.hp, rnd(4, 10) + skill_now(8) / 10); if (!net_heal(T, n)) T.hp += n; T.fatigue = 0; const float h[3] = {T.a.pos[0], T.a.pos[1] + 6, T.a.pos[2]}; world_text("+" + std::to_string(n), h, 90, 255, 90); log_line("You heal " + std::to_string(n) + " hit points."); update_digits(); return true;
}
void use_steal(LiveActor& T, int ent) {
    if (T.steal_tried > A.t) { say(T.name + " is watching you.", 2); return; } int pe = T.special[1]; const int c = std::clamp(skill_now(13) + 25 + (A.sneaking ? 15 : 0) - 4 * pe, 5, 95); if (rnd(1, 100) <= c) { log_line("You go through " + T.name + "'s belongings."); open_container(ent); A.steal_from = ent; return; }
    T.steal_tried = A.t + 30; net_use(6, ent); log_colored("You're caught stealing!", 2); A.sneaking = false; const int ti = actor_of_id(kEntBase + ent); if (ti >= 0) { A.world.notify_attack(kPlayerId, id_of_actor(ti), false, 0); if (!T.scripted && rnd(1, 100) <= 40) { T.hostile = true; T.target = A.player; } }
}

// ------------------------------------------------------------------------------------------------ aba Game: os botoes giratorios e as chaves do original
struct Dial { const char* pic; const char* key; int n, def; bool dial; }; const Dial kDials[] = {{"picGameDifficulty", "GameDifficulty", 3, 0, true}, {"picCombatDifficulty", "CombatDifficulty", 3, 0, true}, {"picViolenceLevel", "ViolenceLevel", 4, 2, true}, {"picTargetHighlight", "TargetHighlight", 3, 1, true}, {"picCombatMode", "CombatMode", 3, 1, true},
    {"picCombatMessages", "CombatMessages", 2, 0, false}, {"picCombatTaunts", "CombatTaunts", 2, 1, false}, {"picLanguageFilter", "LanguageFilter", 2, 0, false}, {"picRunning", "AlwaysRun", 2, 0, false}, {"picSubtitles", "Subtitles", 2, 1, false}, {"picItemHighlight", "ItemHighlight", 2, 1, false}, {"picAffectPlayerSpeed", "AffectPlayerSpeed", 2, 0, false}};
void refresh_dials() { GuiScreen* s = scr("Options_Game"); if (!s) return; for (const Dial& d : kDials) { const int v = opt_int(d.key, d.def, d.n); s->set_image(d.pic, std::string(d.dial ? "f3_options_dial_0" : std::string(d.pic) == "picAffectPlayerSpeed" ? "f3_options_check_0" : "f3_options_switch_0") + std::to_string(v + 1) + ".tga"); } }
bool dials_click(float x, float y) {
    GuiScreen* s = scr("Options_Game"); if (!s || A.opt_tab != TAB_GAME) return false; x -= s->offset_x; y -= s->offset_y; for (const Dial& d : kDials) { const GuiWidget* w = s->find(d.pic); if (!w || x < static_cast<float>(w->rect.x0) - 6 || x >= static_cast<float>(w->rect.x1) + 6 || y < static_cast<float>(w->rect.y0) - 6 || y >= static_cast<float>(w->rect.y1) + 6) continue; const int v = (opt_int(d.key, d.def, d.n) + 1) % d.n; set_setting(d.key, static_cast<float>(v)); save_settings(); refresh_dials(); A.audio.sfx("f3_button_down_01"); LOGF("opcoes: %s = %d", d.key, v); return true; } return false;
}
