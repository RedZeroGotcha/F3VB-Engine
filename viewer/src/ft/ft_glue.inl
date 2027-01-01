// v24: a ponte entre o jogo (game_main.cpp, que inclui este arquivo) e o Fallout Tactics (ft_game.h): achar a pasta, abrir, controles, teste.
// Onde o jogo costuma ficar: a pasta do F3VB.ini, ao lado do F3VB, Epic, GOG, Steam e o instalador antigo (Windows e Linux); no Android
// as pastas em que a pessoa costuma copiar. Nada e instalado nem baixado: precisa da copia da propria pessoa.
std::string find_tactics() {
    std::vector<std::string> v{A.cfg.get("TacticsFolder"), env_utf8("F3VB_TACTICS_DIR"), path_join(A.exe, "tactics"), path_join(A.exe, "fallouttactics")};
#if defined(_WIN32)
    for (const char* d : {"C:", "D:", "E:", "F:", "G:"})
        for (const char* p : {"\\Program Files\\Epic Games\\fallouttactics", "\\Epic Games\\fallouttactics", "\\GOG Games\\Fallout Tactics", "\\Program Files (x86)\\GOG Galaxy\\Games\\Fallout Tactics",
                              "\\Program Files (x86)\\Steam\\steamapps\\common\\Fallout Tactics", "\\SteamLibrary\\steamapps\\common\\Fallout Tactics", "\\Program Files (x86)\\14 Degrees East\\Fallout Tactics"}) v.push_back(std::string(d) + p);
#elif defined(__ANDROID__)
    for (const char* r : {"/storage/emulated/0/", "/storage/emulated/0/Download/", "/storage/emulated/0/F3VB/"})
        for (const char* p : {"fallouttactics", "Fallout Tactics", "FalloutTactics", "tactics"}) v.push_back(std::string(r) + p);
    { const std::string f = f3v_posix::app_files_dir(); if (!f.empty()) v.push_back(f + "/tactics"); }
#else
    const std::string h = env_utf8("HOME");
    for (const char* p : {"/.local/share/Steam/steamapps/common/Fallout Tactics", "/.steam/steam/steamapps/common/Fallout Tactics", "/GOG Games/Fallout Tactics", "/Games/Heroic/fallouttactics", "/Games/fallouttactics", "/Games/fallout-tactics"}) v.push_back(h + p);
#endif
    for (const std::string& p : v) if (!p.empty() && !ft::Files::find_core(p).empty()) return p;
    return "";
}
bool pick_tactics_folder(std::string& err) {
#ifdef _WIN32
    const std::string p = pick_folder(A.hwnd, widen(tr("F3VB: escolha a pasta do Fallout Tactics (a que tem a pasta core)")).c_str(), A.cfg.get("TacticsFolder"));
    if (p.empty()) return false;
    if (ft::Files::find_core(p).empty()) { err = tr("Esta pasta não é a do Fallout Tactics."); LOGF("tactics: pasta recusada %s", p.c_str()); return false; }
    A.cfg.values["TacticsFolder"] = p; save_settings(); LOGF("tactics: pasta gravada %s", p.c_str());
    return true;
#else
    (void)err;
    picker::g_tactics = true;
    const bool ok = run_folder_picker();
    picker::g_tactics = false;
    return ok;
#endif
}
// v24.1: o Tactics e um jogo SEPARADO do Van Buren: e escolhido no launcher, nao precisa da demo e, ao sair, volta para o launcher.
void tactics_failed(const std::string& why) {                       // nao abriu: volta para o launcher com o aviso
    LOGF("tactics: %s", why.c_str()); A.ft.reset(); g_launcher_status = why; A.want_launcher = true; A.mode = Mode::Tactics;
}
void enter_tactics() {
    std::string dir = find_tactics(), err;
    if (dir.empty()) {
        LOGF("tactics: pasta do jogo nao encontrada: abre o seletor");
        if (!pick_tactics_folder(err)) { tactics_failed(err.empty() ? std::string(lang_pt() ? "Escolha a pasta do Fallout Tactics (aba JOGO)." : "Choose the Fallout Tactics folder (GAME tab).") : cp(err)); return; }
        dir = A.cfg.get("TacticsFolder");
    }
    ft::Game::Host h; h.ui = A.gl.get(); h.pt = lang_pt(); h.touch = A.touch;
    h.log = [](const std::string& s) { LOGF("%s", s.c_str()); };
    h.play = [](const std::string& w, float vol, float pan) { Mixer::VoiceParams p; p.volume = vol; p.pan = pan; A.audio.voice("ft:" + w, p); };
    h.loop = [](const std::string& w, float vol) { Mixer::VoiceParams p; p.volume = vol; p.loop = true; return A.audio.voice("ft:" + w, p); }; h.loop_vol = [](int id, float v) { if (v < 0) A.audio.stop_voice(id); else A.audio.set_voice(id, v, 0); };
    h.music = [](const std::string& f, bool) { A.audio.stop_music(); if (!f.empty()) A.audio.music({}, "ft:" + f); };
    h.voice = [](const std::string& f) { static int id = -1; if (id >= 0) A.audio.stop_voice(id); id = -1; if (f.empty()) return; Mixer::VoiceParams p; p.volume = setting("SpeechVolume", 1.f); id = A.audio.voice("ft:" + f, p); };
    h.turn_mode = std::clamp(static_cast<int>(setting("TacticsTurns", 0.f)), 0, 2); h.classic_hud = setting("TacticsHud", 1.f) > 0.5f; h.light_mode = std::clamp(static_cast<int>(setting("TacticsLight", 0.f)), 0, 2);
    h.set_option = [](const char* k, int v) { set_setting(k, static_cast<float>(v)); save_settings(); };
    h.text = [](const char* k, const std::string& d) { const std::string s = A.cfg.get(k); return s.empty() ? d : s; }; h.set_text = [](const char* k, const std::string& v) { A.cfg.values[k] = v; save_settings(); };      // v24.3: nome e IP da rede
    // v24.2: a interface original, os filmes, os volumes e a foto do jogo salvo
    h.orig_ui = setting("TacticsUI", 1.f) > 0.5f; h.option = [](const char* k, int d) { return static_cast<int>(setting(k, static_cast<float>(d))); };
    h.movie = [](const std::vector<std::string>& v) { if (A.ft_test) { for (const std::string& s : v) LOGF("tactics-teste: filme %s", s.c_str()); if (A.ft_test != 2) return; } A.audio.stop_music(); std::vector<std::string> q; for (const std::string& s : v) q.push_back("ft:" + s); play_videos(q, [] { A.mode = Mode::Tactics; if (A.ft) A.ft->music_again(); }); };
    h.volume = [](int i) { static const char* k[4] = {"MasterVolume", "SfxVolume", "MusicVolume", "SpeechVolume"}; static const float d[4] = {1, 1, 0.6f, 1}; return setting(k[std::clamp(i, 0, 3)], d[std::clamp(i, 0, 3)]); };
    h.set_volume = [](int i, float v) { static const char* k[4] = {"MasterVolume", "SfxVolume", "MusicVolume", "SpeechVolume"}; set_setting(k[std::clamp(i, 0, 3)], std::clamp(v, 0.f, 1.f)); apply_volumes(); save_settings(); };
    h.photo = [](const std::string& path) {                        // o ultimo quadro, reduzido para 280 x 166
        std::vector<std::uint8_t> px(static_cast<std::size_t>(A.w) * static_cast<std::size_t>(A.h) * 3); glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, A.w, A.h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
        const int W = 280, H = 166; std::vector<std::uint8_t> o(static_cast<std::size_t>(W * H) * 3); const float s = std::min(static_cast<float>(A.w) / static_cast<float>(W), static_cast<float>(A.h) * 0.78f / static_cast<float>(H)); const float x0 = (static_cast<float>(A.w) - s * static_cast<float>(W)) / 2, y0 = static_cast<float>(A.h) * 0.22f;
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) { const int sx = std::clamp(static_cast<int>(x0 + s * (static_cast<float>(x) + 0.5f)), 0, A.w - 1), sy = std::clamp(static_cast<int>(y0 + s * (static_cast<float>(y) + 0.5f)), 0, A.h - 1); std::memcpy(&o[static_cast<std::size_t>(y * W + x) * 3], &px[(static_cast<std::size_t>(sy) * static_cast<std::size_t>(A.w) + static_cast<std::size_t>(sx)) * 3], 3); }
        write_bmp24(path, W, H, o); return true;
    };
    h.save_dir = path_join(A.exe, "saves"); CreateDirectoryW(widen(h.save_dir).c_str(), nullptr);
    A.ft = std::make_unique<ft::Game>(h);
    if (!A.ft->open(dir, err)) { tactics_failed(cp(tr("O Fallout Tactics não abriu: ") + err)); return; }
    if (A.cfg.get("TacticsFolder").empty()) { A.cfg.values["TacticsFolder"] = dir; save_settings(); }
    A.audio.stop_music(); A.audio.stop_ambient(); A.sounds.clear();
    A.mode = Mode::Tactics; A.esc_open = false; A.panel = 0; A.msg_open = false;
    const int z = A.h >= 1400 ? 3 : A.h >= 1000 ? 2 : 1;
    A.ft->zoom = A.touch && A.h >= 700 && z == 1 ? 1.5f : static_cast<float>(z);
    LOGF("== Fallout Tactics (experimental) == %s", dir.c_str());
    if (!A.ft_start.empty()) { A.ft->start(A.ft_start, A.ft_start.rfind("missions/", 0) == 0 ? 8 : 0); A.ft_start.clear(); }
    else A.ft->start_ui();
}
// F3VB --tactics-teste: joga sozinho em algumas cenas (anda, luta, saqueia, muda de zoom), mede e grava fotos em logs/ (sem ninguem mexer)
void tactics_test() {
    static const struct { const char* m; int n; const char* k; } kS[] = {
        {"missions/skirmish/junkyard.mis", 0, "raiders"}, {"missions/skirmish/junkyard.mis", 8, "raiders"}, {"missions/assault/lost vault.mis", 6, "robots"}, {"missions/skirmish/high noon.mis", 8, "beastlords"},
        {"campaigns/missions/core/mission01.mis", 0, ""}, {"campaigns/missions/core/mission02.mis", 0, ""}, {"campaigns/missions/core/bunker01.mis", 0, ""}, {"campaigns/missions/core/mission04.mis", 0, ""}};
    static int i = -1, phase = 0, bad = 0, frames = 0, step = 0, loots = 0;
    static double t0 = 0, worst = 0, last = 0;
    static std::string out;
    static ft::V3 p0;
    auto shot = [](const char* tag) {
        char b[64]; std::snprintf(b, sizeof b, "tactics_%d_%s.bmp", i, tag);
        out = path_join(path_join(A.exe, "logs"), b);
        tactics_test_shot = [] { launcher::save_shot(out); tactics_test_shot = nullptr; };
    };
    if (A.ft->loading()) return;
    if (A.ft_test == 3) {                                          // --tactics-telas: uma foto de cada tela
        static int page = -1; static double next = 0; static std::string nm; if (A.t < next) return;
        if (!nm.empty() && nm != "?") { out = path_join(path_join(A.exe, "logs"), "tela_" + std::string(page < 10 ? "0" : "") + std::to_string(page) + "_" + nm + ".bmp"); launcher::save_shot(out); }
        nm = A.ft->test_page(++page); if (nm.empty()) { LOGF("tactics-telas: %d telas", page); A.ft_test = 0; PostQuitMessage(0); return; } next = A.t + 0.6; return;
    }
    if (A.ft_test == 4) {                                          // --tactics-rede: dois programas, um hospeda e o outro entra
        static double next = 0, began = -1, over = -1; static std::string was; static int n = 0; if (A.t < next) return; next = A.t + 0.25; const std::string s = A.ft->net_auto(A.ft_net); if (s != was) { LOGF("tactics-rede: %s", s.c_str()); was = s; }
        if (s == "jogo" && began < 0) began = A.t; if (began > 0 && n < 3 && A.t > began + 2 + 6 * n) { out = path_join(path_join(A.exe, "logs"), "rede_" + std::to_string(n++) + ".bmp"); launcher::save_shot(out); }
        if (s.rfind("fim", 0) == 0 && over < 0) over = A.t; if (over > 0 && A.t > over + 1.5) { out = path_join(path_join(A.exe, "logs"), "rede_placar.bmp"); launcher::save_shot(out); A.ft_test = 0; PostQuitMessage(0); } if (s.rfind("erro", 0) == 0) { A.ft_test = 0; PostQuitMessage(1); } return;
    }
    if (phase == 0) {
        if (++i == static_cast<int>(std::size(kS))) { phase = 3; step = 0; t0 = A.t; return; }
        if (i > static_cast<int>(std::size(kS))) { LOGF("tactics-teste: %d cena(s), %d falha(s), %d saque(s)", i, bad, loots); A.ft_test = 0; PostQuitMessage(0); return; }
        A.ft->start(kS[i].m, kS[i].n, kS[i].k); phase = 1; return;
    }
    if (phase == 3) {                                              // campanha: nova, turnos, pular, mapa-mundi, salvar/ler, base
        static const double kWait[] = {0.2, 5.0, 1.0, 9.0, 0.5, 1.0, 1.0, 6.0, 1.0}; static const char* kN[] = {"nova", "missao 1", "turnos", "volta da vez", "mapa-mundi", "salvar e ler", "viajar", "base", "limpar"};
        if (A.t - t0 < kWait[step]) return;
        const std::string e = A.ft->test_campaign(step); LOGF("tactics-teste: campanha: %s: [%s] %s", kN[step], e.empty() ? "ok" : "FALHOU", e.c_str()); if (!e.empty()) ++bad;
        if (step == 1) shot("campanha"); if (step == 4) shot("mapa_mundi"); if (step == 7) shot("base");
        t0 = A.t; if (++step >= 9) phase = 0; return;
    }
    if (!A.ft->playing()) { LOGF("tactics-teste: [FALHOU] %s nao abriu", kS[i].m); ++bad; phase = 0; return; }
    ft::World& W = *A.ft->world(); ft::Actor& P = W.actors[static_cast<std::size_t>(W.player)];
    W.god = true;
    if (phase == 1) { t0 = last = A.t; p0 = P.p; frames = step = 0; worst = 0; phase = 2; return; }
    const double e = A.t - t0; ++frames; worst = std::max(worst, A.t - last); last = A.t;
    auto at = [&](int n, double when) { if (step == n && e >= when) { ++step; return true; } return false; };
    if (at(0, 0.5)) shot("a");
    if (at(1, 1.0)) A.ft->key('E');
    if (at(2, 2.5)) for (int k = 0; k < 24; ++k) { const float q = static_cast<float>(k) * 0.7f; if (A.ft->click_world({P.p.x + std::cos(q) * 30, P.p.y, P.p.z + std::sin(q) * 30})) break; }
    if (at(3, 4.5)) { int b = -1; float bd = 1e9f; for (const ft::Actor& a : W.actors) if (a.hostile && !a.dead) { const float d = std::hypot(a.p.x - P.p.x, a.p.z - P.p.z); if (d < bd) { bd = d; b = a.id; } } if (b >= 0) W.order_attack(W.player, b); }
    if (at(4, 8.0)) shot("b");
    if (at(5, 8.3)) A.ft->key('I');
    if (at(6, 8.8)) shot("mochila");
    if (at(7, 9.0)) { A.ft->key(VK_ESCAPE); A.ft->wheel(-1); }
    if (at(8, 11.0)) shot("longe");
    if (at(9, 11.5)) { A.ft->wheel(1); A.ft->key('M'); }
    if (at(10, 12.0)) shot("cenas");
    if (at(11, 12.2)) { A.ft->key(VK_ESCAPE); int b = -1; float bd = 160; for (std::size_t k = 0; k < W.objs.size(); ++k) { const ft::Object& o = W.objs[k]; if ((o.kind != ft::Object::CONTAINER && o.kind != ft::Object::CORPSE) || o.locked || o.gone || o.items.empty()) continue; const float d = std::hypot(o.p.x - P.p.x, o.p.z - P.p.z); if (d < bd) { bd = d; b = static_cast<int>(k); } } if (b >= 0) W.order_use(W.player, b); }
    if (at(12, 17.0)) { shot("saque"); if (A.ft->panel == ft::Game::LOOT) { ++loots; LOGF("tactics-teste: janela de saque aberta"); } }
    if (e > 17.3) {
        const float d = std::hypot(P.p.x - p0.x, P.p.z - p0.z); const bool ok = d > 2 && A.ft->stats.tiles > 100 && !P.dead; if (!ok) ++bad;
        const auto& s = A.ft->stats;
        LOGF("tactics-teste: [%s] %s | %d quadros, media %.1f fps, pior %.0f ms | andou %.0f, mortes %d | %d ladrilhos, %d sprites, %d desenhos, ordem %.2f ms, textura %zu MB, carregou em %.2f s", ok ? "ok" : "FALHOU", kS[i].m, frames, frames / e, worst * 1000,
             static_cast<double>(d), W.kills, s.tiles, s.sprites, s.draws, static_cast<double>(s.sort_ms), s.tex_mb, static_cast<double>(s.load_s));
        phase = 0;
    }
}
void tactics_tick(float dt) {
    if (!A.ft) { A.want_launcher = true; return; }
    ft::Game::Input in; in.focus = GetForegroundWindow() == A.hwnd; in.mx = A.mx; in.my = A.my;
    if ((in.focus || A.ft_test) && !A.msg_open) {
        auto key = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0 ? 1.f : 0.f; };
        if (in.focus) { in.walk_x = std::max(key('D'), key(VK_RIGHT)) - std::max(key('A'), key(VK_LEFT)); in.walk_y = std::max(key('W'), key(VK_UP)) - std::max(key('S'), key(VK_DOWN)); }
        if (g_pad.walk_mag > 0.15f) { in.walk_x = g_pad.walk_s; in.walk_y = g_pad.walk_f; }
        A.ft->set_add_key(key(VK_SHIFT) > 0 || key(VK_CONTROL) > 0);
        A.ft->update(dt, in, A.w, A.h);
    }
    if (A.ft_test) tactics_test();
    if (A.ft->wants_exit()) { LOGF("tactics: volta ao launcher"); A.audio.stop_music(); A.ft.reset(); A.want_launcher = true; }
}
