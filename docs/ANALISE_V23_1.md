# Análise do v23.1 — o que foi estudado no original e o que saiu disso

Tudo aqui foi conferido nos dados da demo (`.veg`, `.amx` desmontados com `f3vb amxdis`, `.int`, `English.stf`, `.gr2`) e testado no
autoteste. "[hipótese]" marca o que não dá para provar só com os dados.

## 1. Eyebot quebrado do Vault
- **Quem põe em pane:** o script `FloatingEyeBot01` chama `A_PlayAnim(490)` (= animação de pane, não de levantar) e `AttachVEG` do
  `FX_State_FloatingEyeBot_Broken_01`. O F3VB antes apagava os efeitos dos scripts logo depois (o `vfx.clear()` vinha depois do
  `OnCreate`): corrigido (os efeitos das entidades e dos scripts nascem antes do jogo começar e não são apagados).
- **O efeito** (lido campo a campo):
  - raio (`LIGHTNING`) do osso raiz (deslocado −0,03 −0,04 −0,08) ao osso `BONE_WEAPON_1`, miolo branco (alfa 150, `InnerGlow`),
    contorno azul com alfa 0, largura 0,01–0,02, vida 0,01–0,1 s, refeito sem pausa (pisca sem parar), galhos 50%;
  - faíscas (`particlesystem 'sparks2'`): azuis, 3 por vez, 0,3 s, gravidade −10, **com rastro** (`VFXPARTICLETRAILTYPE_LINE`, rastro
    branco somando, 0,05 s) — o rastro era a parte que faltava: agora desenhado;
  - som em laço.
  O efeito é pequeno e fino de propósito (é um robô "morrendo"); o **azul no corpo** que se vê na demo vem da **seleção** (mouse em cima:
  tinta ciano pulsando + discos no chão), que o F3VB já tinha e agora também vale com ele deitado. Print: `autoteste_9_eyebot_pane.bmp`.
- **Conserto:** a include genérica dos scripts (`GetUsableSkills`) faz: se a vida está abaixo da máxima (`GetCurrentHP/GetMaxHP < 1,0`),
  robô (`GetRace == 5`) ganha **"Mechanics - Repair"** (perícia 1) e o resto ganha **"Medic - Heal Wounds"** (perícia 2); depois vêm as
  perícias próprias do script. O Eyebot conserta, `stand_up` (ProneB → Def_1H_Idle), "You successfully repair the damaged eyebot.",
  "SYSTEMS CHECK ... PASS".

## 2. Gerador e computador do Vault
- O **gerador** (`00_TutorialGenerator01`) só tem "Mechanics - Repair" (101). O F3VB oferecia também "Medic - Heal Wounds" porque objetos
  sem vida respondiam vida 0 de máxima 1 ("ferido"): agora objetos respondem vida = máxima.
- **Erro achado na VM:** a lista do `GetUsableSkills` é um array reservado no heap da VM, e o heap **não vem zerado**: sobravam entradas
  de chamadas antigas (lista crescendo a cada chamada, texto "PE" solto). Corrigido em `World::usable_skills` (zera o array).
- Sequência conferida no jogo (autoteste, passo 12): conserta o gerador → o script troca `FX_ElectricalTechGeneratorSmoking_01` por
  `FX_ElectricalTechGeneratorActive_01` → alguns segundos depois avisa os computadores (mensagem 20) → o `Computer07c` passa de
  "Needs Power..." para "Life Support On - You successfully activate the vault's life support system.".

## 3. Containers trancados
O `English.stf` só tem textos de tranca para **portas** (670 "The door is locked.", 672/848 "You ... unlock the door.", 666
"Security - Unlock"). Nenhum container da demo é trancado e não há texto para isso: não há o que portar. O fluxo de perícia do F3VB vale
para qualquer entidade cujo script tenha `GetUsableSkills`.

## 4. Porta grande do Vault (`DS_Vault13_Doors{2}MainDoor`)
O modelo existe nos `.grp`, mas **nenhum mapa da demo coloca essa entidade** (só aparece no navegador de objetos). Não há o que animar no
jogo. A porta do Vault que abre pelo console da Mesa (`DS_Mesa_VEntrance`) já abre com `A_PlayAnim` e som.

## 5. Avisos (`Feedback.int`)
`FeedbackWin` [130,140 451×24] com a pele `quickslot.ini` e `FeedbackLine` (Fallouty 9, branco, à esquerda). O F3VB usava um aviso verde
próprio; agora usa essa tela no jogo (centrada na largura). `FeedbackOriginal=0` volta ao verde.

## 6. Rastros (trails) dos `.veg`
34 efeitos usam `ParticleTrailType = VFXPARTICLETRAILTYPE_LINE` (faíscas, traçantes, cápsulas, explosões, ricochete, tiros das armas).
Campos usados: `TrailInterval` (um ponto a cada N s), `TrailLifetime` (quanto cada ponto vive), `BeginTrailColor/Alpha/Scale` (na
partícula) → `EndTrail*` (na ponta velha), `TrailModulate2x`, `TrailRenderPhase` (`RP_BLEND_ADD`). [hipótese] a largura do rastro =
metade do tamanho da partícula (mínimo 0,04): o arquivo não traz largura própria.

## 7. Passos
Cada passo de humano toca o som (`FX_Foot_Hum_<chão>_Base.psf`, já no v23) e agora também o efeito `FX_FootL/R_Hum_<chão>_Base_01`
(pegada `footprint_l/r.tga` + poeirinha), pé esquerdo e direito alternados. Chão por mapa: Vault/abrigo = Metal, Junktown = Sand,
minas = Wood ([hipótese]: o original deve ler o material do chão; a demo não tem tabela de chão por triângulo que tenhamos achado).

## 8. Telhados
O open-vanburen esmaece o telhado em 0,45 s; o F3VB sumia na hora. Agora some e volta em 0,45 s (o telhado esmaecendo vai para a
passada transparente com o alfa da cor multiplicado).

## 9. Arma na mão e munição
- As animações dependem da **classe da arma** (`Una`, `1H`, `2HH`): `HumM_Com_Una_Maintenance_01` (recarregar desarmado) não existe, só
  `..._1H_...` e `..._2HH_...`. O boneco do jogador era montado uma vez (com o soco) e nunca trocava; agora, ao trocar a arma da mão 1,
  ele é remontado com o modelo da arma (`WP_*`) e as animações da classe dela, guardando posição e direção.
- Munição: cada tiro gasta uma bala do pente (`GIWP [6]/[7]`); pente vazio → procura no inventário a caixa do mesmo tipo (`.AMO`),
  recarrega com `Com_<classe>_Maintenance_01` e escreve "Reloaded: <munição>"; sem caixa → "Out of ammo.".

## 10. O que continua em aberto
- Tamanho do fogo do carro e da tocha comparado ao print do original [hipótese de escala ×10 do VEG; sem print novo para medir].
- Mapa da área (`AreaMap.int`): a imagem do mapa não está nos dados (o original deve gerar do `.map`).
- Troca com NPC vivo (`StartStore`): nenhum script da demo chama (o autoteste lista as nativas chamadas sem efeito: nenhuma).
- Combate por turnos (o F3VB é tempo real de propósito).
