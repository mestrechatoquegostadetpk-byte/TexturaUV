# TexturaUV — Fase 1

Pinte modelos 3D (OBJ) direto no celular: pincel, borracha, espelho X/Y/Z, sem emendas nas bordas das ilhas UV, exportando a textura em PNG.
Arquitetura e plano completo: [ARQUITETURA.md](ARQUITETURA.md).

## Como gerar o APK

> **Importante:** o **Android Studio é um programa de computador** (Windows, Mac ou Linux). Ele **não instala em celular**
> (o site mostra "Download indisponível / dispositivo não compatível" quando aberto no celular — isso é normal).
> Sem computador, use a **Opção B** (compilar na nuvem, só com o celular).

## Opção B — sem computador: o GitHub compila o APK para você (grátis)
1. Crie uma conta em <https://github.com> e um repositório novo, vazio, chamado `TexturaUV` (privado, se preferir).
2. Crie um **token**: GitHub → foto do perfil → *Settings → Developer settings → Personal access tokens → Tokens (classic) → Generate new token (classic)*,
   marque as permissões **repo** e **workflow**, gere e copie o token (ele serve de "senha" no passo 4).
3. No celular, instale o **Termux** pelo **F-Droid** (a versão da Play Store é antiga): <https://f-droid.org/packages/com.termux/>.
4. No Termux, rode (troque `SEU_USUARIO`, o nome e o e-mail):
   ```bash
   pkg update -y && pkg install -y git unzip
   termux-setup-storage
   cd ~ && unzip ~/storage/downloads/TexturaUV-Fase1.zip && cd TexturaUV
   git config --global user.name "Seu Nome"
   git config --global user.email "seu@email.com"
   git init -b main && git add . && git commit -m "TexturaUV Fase 1"
   git remote add origin https://github.com/SEU_USUARIO/TexturaUV.git
   git push -u origin main
   ```
   Quando pedir *Username*, digite seu usuário; em *Password*, cole o **token**.
5. No GitHub, abra o repositório → aba **Actions** → **Gerar APK**. Leva uns 10–20 minutos.
6. Quando ficar verde ✓, abra a execução → role até **Artifacts** → baixe **TexturaUV-apk** (vem num .zip) → extraia → toque em `app-debug.apk` para instalar
   (permita "instalar apps desconhecidos" para o navegador/gerenciador de arquivos).
7. Se ficar vermelho ✗: abra o passo que falhou, copie as últimas linhas do erro e me envie.

## Opção A — com computador (Android Studio)

### 1. Instale o necessário (uma vez)
1. **Android Studio** recente (Ladybug 2024.2 ou mais novo): <https://developer.android.com/studio>
2. Abra *Settings/Preferências → Languages & Frameworks → Android SDK* e confirme:
   * aba **SDK Platforms**: *Android 15 (API 35)* marcado;
   * aba **SDK Tools**: marque **NDK (Side by side)** e **CMake 3.22.1** (use *Show Package Details* para escolher a versão), depois *Apply*.

### 2. Abra o projeto
1. *File → Open…* e escolha a pasta `TexturaUV` (a que tem `settings.gradle.kts`).
2. Aguarde o *Gradle Sync* (baixa dependências, precisa de internet na primeira vez).
   Se o Android Studio sugerir atualizar o plugin do Android (AGP) ou o Gradle, pode aceitar.

### 3. Rodar no celular
1. No celular: *Configurações → Sobre o telefone →* toque 7 vezes em "Número da versão" → *Opções do desenvolvedor →* ative **Depuração USB**.
2. Conecte por USB, aceite a autorização no celular, escolha o aparelho na barra superior e clique em ▶ **Run**.

### 4. Gerar só o arquivo APK
* Pelo menu: *Build → Build Bundle(s) / APK(s) → Build APK(s)*.
* Ou pelo terminal, na pasta do projeto:
  ```bash
  ./gradlew assembleDebug        # Windows: gradlew.bat assembleDebug
  ```
  O arquivo sai em `app/build/outputs/apk/debug/app-debug.apk`. Instale com `adb install -r app/build/outputs/apk/debug/app-debug.apk`
  ou copie para o celular e abra (permita "instalar apps desconhecidos").
* `assembleRelease` gera um APK menor e mais rápido, assinado com a chave de **debug** (só para teste; para publicar, crie sua chave em *Build → Generate Signed Bundle/APK*).

> O código Kotlin/Gradle não pôde ser compilado no ambiente onde foi escrito (sem Android SDK). Se aparecer algum erro de compilação,
> copie a mensagem completa e me envie que eu corrijo.

## Como usar
1. **Abrir** (ícone de pasta) → escolha um `.obj` (há exemplos em `samples/`) → escolha o tamanho da textura (1024 é um bom começo).
2. **1 dedo** pinta. **2 dedos** giram (arrastar) e dão zoom (pinça). **3 dedos** movem a câmera. O botão **Mover** faz 1 dedo girar.
3. **Cor**: roda + quadrado, sliders, código hex, paleta e recentes. **Pincel**: tamanho/opacidade (e dureza no modo avançado).
4. **Espelho**: liga X/Y/Z; o plano aparece no modelo; no modo avançado dá para mudar a posição do plano.
5. **Vista**: com luz / só textura, vistas prontas, enquadrar, limpar textura. **Exportar PNG** salva a textura.

Se o modelo não tem UV, o app usa um mapeamento provisório em cubo (avisa na tela). O editor de UV chega na Fase 3.

## Testes no computador (sem celular)
Precisam de `g++` (C++17) e `zlib`.
```bash
app/src/main/cpp/tests/run_tests.sh                  # núcleo: OBJ, BVH, câmera, UV, sangramento, PNG
app/src/main/cpp/tests/host_gl/run_host_gl.sh        # motor completo em OpenGL ES por software (Mesa: libEGL + libGLESv2)
```

## Limitações conhecidas da Fase 1
Sem desfazer/refazer, camadas, balde, conta-gotas nem glTF (Fase 2). Sem pressão de caneta. Sem editor de UV (Fase 3).
Opacidade do pincel é por carimbo (os carimbos se somam dentro do traço). Modelo limitado a 400 mil triângulos.
O projeto ainda não é salvo (só a textura em PNG); o app guarda um autosave temporário apenas para recuperar a pintura se o sistema reciclar o contexto gráfico.
