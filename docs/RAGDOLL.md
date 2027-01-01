# Ragdoll na morte (v22, opcional: `Ragdoll=1` no `F3VB.ini`)

Padrão: `Ragdoll=0`, a animação de morte original da demo (`ProneB_Una_Death_01`...).

## Como funciona
- Física: o ragdoll de corpos rígidos do **RPGGL** (do autor), por XPBD: cápsulas, juntas de esfera (cone + torção) e dobradiças com limites,
  8 subpassos. Foi portado para `viewer/src/ragdoll.*` (namespace `f3v::rd`). O chão é uma função (no F3VB: `Ground::height`).
- `viewer/src/actor_ragdoll.*` monta o ragdoll **a partir da pose dos ossos no momento da morte**, com 13 corpos e 12 juntas:
  - corpos: pelve, tronco, cabeça, braços, antebraços, coxas, canelas e pés;
  - ossos do esqueleto humano da demo: `Pelvis`, `Spine_1`, `Neck`, `Head`, `L/R UpperArm`, `Forearm`, `Hand`, `Thigh`, `Calf`, `Foot`.
- A escala vem da própria pose (cabeça ao tornozelo ≈ 1,6 m). Medido: 1 unidade do mapa ≈ 0,33-0,38 m.
- Joelhos e cotovelos são dobradiças com os limites **relativos à pose da morte**.
- O golpe empurra o corpo na direção do ataque (`RagdollForce`, padrão 3,5 m/s).
- A cada quadro, cada osso segue o corpo do ancestral mais próximo que tem corpo. Por exemplo, os dedos seguem o antebraço e a clavícula
  segue o tronco. Isso vale para todas as peças (roupa, cabelo...), porque elas usam os mesmos nomes de osso.
- **Nada de NaN:** se a física sair do finito, o corpo fica na última pose boa.

## Medido na sandbox (`--autoteste` com `Ragdoll=1`)
- Junktown (Corporal Armstrong): os ossos ficam de −0,4 a 1,1 unidade acima do chão, e o corpo para em menos de 3 s.
- Vault (Frank): de −0,3 a 0,9 unidade.
- Print: `logs\autoteste_7_morte_*.bmp`.

## Problemas encontrados e corrigidos
- O chão era procurado a partir do próprio ponto do corpo. Perto das paredes do Vault o corpo "escalava" bordas até o teto, ficando 35-40
  unidades acima do chão. Agora o chão é procurado a partir do nível onde o personagem estava, e contato mais fundo que 0,5 m é ignorado.
- `Actor::height` vem da caixa da pose de bind (6 unidades). A escala agora vem dos ossos na hora da morte.

## Limites
- Sem colisão com paredes (só chão).
- Só humanos (o RPGGL também tem quadrúpede: ligar ao esqueleto do cachorro fica para depois).
