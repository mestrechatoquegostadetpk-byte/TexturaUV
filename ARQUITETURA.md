# TexturaUV — Documento de arquitetura

App Android para texturizar modelos 3D e (nas próximas fases) editar mapeamento UV, com o sistema de
pintura inspirado no Blender e a experiência de uso inspirada no Ibis Paint X.

Estado: **Fase 1 entregue** (seção 9). Este documento descreve as decisões para o projeto todo.

---

## 1. Resumo das decisões

| Tema | Decisão | Motivo |
|---|---|---|
| Licença | **Sem código do Blender.** Algoritmos reimplementados a partir de conceitos públicos; UV automático (Fase 3) com **xatlas (MIT)** | Portar código do Blender (GPL) tornaria o app inteiro GPL. Assim o app pode ter a licença que você escolher (MIT, proprietária, etc.). |
| Linguagem | **Kotlin (UI) + C++17 (núcleo, via NDK)** | Núcleo de malha/pintura precisa de desempenho e é testável no computador, sem celular. |
| UI | **Jetpack Compose (Material 3)** | Painéis deslizantes, retrato/paisagem e temas com pouco código. |
| Gráficos | **OpenGL ES 3.0** | Cobre Android 8+ e todos os aparelhos-alvo; tem render-to-texture, `texelFetch`, texturas inteiras e mipmaps. Vulkan exigiria muito mais código para o mesmo resultado visual nesta escala. |
| Formatos | OBJ (Fase 1). glTF/GLB na Fase 2/3 (parser **tinygltf**, MIT). FBX **fora de escopo** (ver riscos) | FBX é formato proprietário; o SDK oficial não é livre. |
| Pintura | **100% na GPU**, texturas RGBA8 pré-multiplicadas | Atende ao requisito de não copiar a textura para a CPU a cada traço. |
| Plataforma | minSdk 26, arm64-v8a (+ x86_64 só para emulador) | Conforme pedido. |

> **Nota de honestidade sobre o Blender:** você não conseguiu me enviar o `blender-main.zip`, então
> **não li** os arquivos `paint_image_proj.cc`, `uvedit_unwrap_ops.cc`, `uv_parametrizer.cc`, `uv_pack.cc`
> e `pbvh_uv_islands.cc`. Usei apenas os *conceitos* que conheço (pintura por projeção com máscara,
> sangramento de borda, ilhas por ângulo/costura, parametrização LSCM/ABF, empacotamento). Nada foi copiado.
> Se quiser que eu compare com o código real depois, envie esses 5 arquivos.
> Do Ibis Paint X (APK), nada foi aberto nem analisado: só uso a experiência de uso que já conheço
> (painéis, seletor de cor, gestos).

---

## 2. Módulos

```
app/src/main/cpp/
  core/      (C++ puro, sem Android nem GL — testável no computador)
    vec_math.h     vetores, caixas, matrizes (estilo OpenGL)
    mesh.*         malha: vértices únicos + UV/normal por "canto" (como os loops do Blender)
    obj_loader.*   leitor OBJ (v/vt/vn/f, índices negativos, polígonos, usemtl, CRLF)
    bvh.*          BVH: raycast do toque e consulta de esfera do pincel
    camera.*       câmera orbital (órbita, zoom, pan, vistas prontas, raio por pixel)
    uv_bleed.*     cobertura da UV + mapa de sangramento (padding das ilhas)
    symmetry.h     espelhos X/Y/Z no espaço do objeto
    png_writer.*   PNG em fluxo (linha a linha, zlib)
    mesh_asset.*   malha + BVH + mapa de sangramento (montado em thread de fundo)
  render/    (OpenGL ES 3.0)
    gl_util.*      compilar shaders, checar erros
    paint_engine.* pintura em GPU, sangramento, viewport, planos de simetria, export, autosave
  jni_bridge.cpp   ponte Kotlin <-> C++
  tests/           testes do núcleo + teste de integração GL (em software)
app/src/main/java/com/texturauv/app/
  NativeBridge.kt  funções nativas
  PaintGLView.kt   GLSurfaceView + gestos
  PaintViewModel.kt estado e ações
  ui/              Compose: tela, painéis, seletor de cor
```

Módulos futuros previstos: `uv/` (unwrap, seams, pack, projeções), `layers/` (camadas e mescla),
`io/` (glTF, projeto salvo), `render/pbr` (iluminação PBR, HDRI, SSAO).

---

## 3. Pipeline de pintura (Fase 1)

```
toque (px) ──► raio da câmera ──► BVH ──► ponto 3D + normal na malha
                                             │
              (para cada espelho ativo) ◄────┤  ponto/normal espelhados no espaço do objeto
                                             ▼
                      "carimbo": BVH.querySphere(ponto, raio) → triângulos próximos
                      desenha esses triângulos NO ESPAÇO UV em paintTex (FBO)
                      fragment shader: distância 3D do texel ao ponto → forma/dureza do pincel
                                             │
                      passada de sangramento (só na região suja, com scissor)
                      paintTex ──► displayTex  (texel fora da ilha copia o texel de ilha mais próximo)
                                             │
                      viewport 3D amostra displayTex (mipmaps regenerados com limite de frequência)
```

Pontos importantes:

* **Traço contínuo:** carimbos a cada `0,15 × tamanho` px **na tela**, interpolando entre amostras do dedo;
  cada carimbo faz seu próprio raycast, então o traço contorna a silhueta corretamente.
* **Tamanho do pincel em pixels de tela** → raio no mundo na profundidade do ponto tocado
  (o pincel "parece" igual ao dar zoom).
* **Simetria:** espelha-se o ponto 3D e a normal, **não a UV**. Por isso funciona com UV assimétrica.
  Para X+Y ativos há 3 réplicas (X, Y, X+Y); para X+Y+Z, 7.
* **Sangramento:** o mapa (`RG16UI`, 1 texel de origem por texel de destino) é calculado na CPU uma vez por
  modelo/resolução (BFS multi-fonte, raio = `clamp(tam/128, 2..16)` texels) e usado em uma passada de GPU
  restrita ao retângulo sujo. Isso elimina as emendas entre ilhas, inclusive com mipmap.
* **Anti-vazamento (frente/verso):** o fragment shader só pinta onde a normal da superfície aponta para o mesmo
  lado da normal do ponto tocado (`facing > 0.15`, com esmaecimento). Peças finas não "vazam" para trás.
* **Textura:** pré-multiplicada. Borracha = blend `(ZERO, 1−src.a)`. A exportação desfaz a pré-multiplicação.
* **Orientação:** `v=0` é a linha 0 da textura; o PNG sai com `v=1` no topo (padrão OBJ/glTF).
* **Perda de contexto GL:** `setPreserveEGLContextOnPause(true)` + autosave bruto da textura ao pausar;
  se o contexto for recriado, o motor relê o autosave.

### Memória (textura N×N)

| N | paintTex | displayTex + mips | mapa de sangramento | total aprox. |
|---|---|---|---|---|
| 1024 | 4 MB | 5,3 MB | 4 MB | ~14 MB |
| 2048 | 16 MB | 21 MB | 16 MB | ~55 MB |
| 4096 | 64 MB | 85 MB | 64 MB | ~215 MB (+ ~80 MB na CPU: máscara 16 MB + mapa 64 MB) |

O app avisa ao escolher 4096. Limite de malha: **400 mil triângulos** (buffers de vértices por canto: 32 B/vértice).

---

## 4. Riscos e o que é inviável/arriscado no celular (dito claramente)

1. **FBX — não faremos.** O formato é proprietário; o único parser completo é o FBX SDK da Autodesk (licença não livre).
   Alternativas gratuitas parciais (ufbx, MIT) existem; posso avaliar na Fase 5. Para o fluxo prático, glTF/GLB cobre o mesmo uso.
2. **Oclusão ao pintar:** a Fase 1 evita vazamento por normais, mas **não usa buffer de profundidade/ID**.
   Em geometria com camadas paralelas voltadas para o mesmo lado (ex.: roupa sobre corpo) a tinta pode atravessar.
   Solução prevista: passada de ID/profundidade da vista (como o "Occlude" do Blender) — Fase 4.
3. **Opacidade por traço:** hoje a opacidade é **por carimbo** (os carimbos se acumulam dentro do traço).
   Opacidade "de traço inteiro" exige um buffer de traço composto no fim — entra com as camadas (Fase 2).
4. **Mipmaps durante a pintura** são regenerados a cada 8 quadros (e ao soltar o dedo): ao pintar com zoom bem afastado,
   o mip pode ficar alguns quadros atrasado. Visual apenas.
5. **4096 em aparelhos básicos:** pode estourar memória. Há aviso; considerar *tiles* sob demanda na Fase 5.
6. **Pressão/inclinação da caneta:** ainda não. Exige carregar pressão por amostra pelo JNI até o carimbo (Fase 2/4).
7. **Unwrap automático de qualidade** (Smart UV / LSCM) é o maior risco técnico: Fase 3 usará xatlas (MIT) como base
   (mais rápido e robusto que reescrever ABF++) e o editor 2D de UV é grande por si só.
8. **Sombras suaves, SSAO, HDRI** em 60 FPS no modo pintura: serão opcionais e com níveis de qualidade (Fase 4).
9. **Compilação Android:** o código Kotlin/Gradle **não pôde ser compilado no ambiente em que foi escrito**
   (sem SDK/NDK). O C++ foi compilado e testado no computador. Veja a seção 8.

---

## 5. Fases e critérios de aceite

**Fase 1 — Base (entregue).** Importa OBJ, mostra com câmera orbital, pinta direto no modelo (pincel, borracha, espelho X/Y/Z), salva PNG.
Aceite: abrir `samples/*.obj`; pintar sem emendas visíveis nas bordas das ilhas; espelho pinta o outro lado sem tocar; PNG exportado abre fora do app com a pintura no lugar certo.

**Fase 2 — Camadas e ferramentas básicas.** Camadas (ordem, ocultar, travar, opacidade, mesclagem, máscara, agrupar, mesclar), balde (ilha UV/região/face), conta-gotas,
desfazer/refazer, tamanho de textura com reamostragem (nearest/bilinear/bicúbico) e personalizado, lápis sem antialiasing, projeto salvo com camadas, glTF/GLB.
Aceite: 20+ camadas a 2048 sem queda abaixo de 30 FPS em aparelho intermediário; desfazer 50 passos; projeto reabre idêntico.

**Fase 3 — UV.** Unwrap (ângulo, costuras, materiais) com xatlas, costuras manuais, pack (margem/rotação), editor 2D (mover/girar/escalar, seleção, heatmap de estiramento, sobreposição),
projeções planar/cilíndrica/esférica/cúbica, padrão xadrez, texel density, espelho de ilhas, exportar OBJ/GLB com UV nova.
Aceite: nenhum triângulo com área zero, nenhuma sobreposição entre ilhas empacotadas (teste automático), margem respeitada.

**Fase 4 — Render e pincéis.** PBR (Cor, Normal, Rugosidade, Metálico, Emissão), HDRI/matcap, sombras, SSAO opcional, wireframe/solid/material/texture/UV overlay, qualidade ajustável,
pincéis com textura de ponta/espaçamento/pressão, modos de mesclagem, borrar, desfocar, clone, gradiente, texto/forma, seleção com máscara, oclusão por ID.

**Fase 5 — Polimento.** Desempenho (tiles, memória), exportações finais, tutorial/tooltips completos, modo iniciante/avançado refinado, testes em aparelhos reais.

---

## 6. Tratamento de ambiguidades do pedido

* "Pincel/lápis/balde…": só pincel e borracha na Fase 1, o resto nas fases indicadas.
* "Opacidade": ver risco 3.
* "Espelho no editor de UV": Fase 3.

## 7. Testes

* `tests/run_tests.sh` — núcleo C++ (3571 verificações): OBJ (quads, polígonos, índices negativos, erros), normais, BVH contra força bruta,
  câmera (projeção ↔ raio), simetria, UV (nenhum triângulo vazio, nenhuma sobreposição, UVs em [0,1]), mapa de sangramento, PNG (CRCs, inflate, pixels).
* `tests/host_gl/run_host_gl.sh` — motor completo em **OpenGL ES por software (Mesa)**: pinta de verdade, lê texels de volta e confere
  pintura, borracha, espelho, traço contínuo, opacidade/dureza, sangramento, render 3D, PNG, autosave/restauro e troca de modelo (40 verificações).

## 8. O que foi e o que não foi verificado

| Item | Situação |
|---|---|
| Núcleo C++ (malha, OBJ, BVH, câmera, UV, sangramento, PNG, simetria) | Compilado e testado (ASan + UBSan) |
| Motor GL (shaders, FBO, pintura, sangramento, export, autosave) | Executado em GL ES 3 por software; **não** testado em GPU móvel real |
| Kotlin / Compose / Gradle / CMake do Android | **Não compilado** aqui (sem Android SDK/NDK). Escrito com APIs estáveis; um compilador Kotlin foi rodado só para checar sintaxe (sem erros além dos de bibliotecas ausentes) |
| Gestos de toque, tamanho dos botões, aparência | **Não testado em aparelho** |

## 9. Estado da Fase 1

Feito: importar OBJ (com normais/UV originais ou UV provisória cúbica), escolha de resolução 512–4096, câmera orbital (2 dedos gira/zoom, 3 dedos move, modo "Mover"),
vistas prontas, pincel (tamanho/opacidade/dureza), borracha, espelho X/Y/Z com origem e plano visível, seletor de cor (roda, SV, HSV/RGB, hex, paleta, recentes),
sangramento nas bordas, exportação PNG, autosave, retrato/paisagem, pt/en, tutorial, modo iniciante/avançado.

Falta (planejado): camadas, desfazer/refazer, balde, conta-gotas, glTF, projeto salvo, pressão da caneta, UV (tudo da Fase 3), PBR e render avançado.
