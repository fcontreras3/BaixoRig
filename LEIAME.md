# BaixoRig (VST3)

Cadeia: Compressor estilo 76 -> Drive -> Amplificador -> Caixa (8x10, 4x10, 1x15) -> IR do usuário.
Cada bloco pode ser desligado. Timbres inspirados em equipamentos clássicos; não são
emulações oficiais nem cópias exatas de circuitos.

## Como gerar o VST3

### Opção 1: pelo GitHub (não precisa instalar compilador)
1. Crie uma conta em github.com e um repositório novo.
2. Envie TODO o conteúdo desta pasta, inclusive a pasta `.github`.
   O GitHub Desktop facilita; no upload pelo navegador, pastas ocultas costumam ficar de fora.
3. Abra a aba Actions, escolha "Compilar VST3" e espere terminar.
4. Baixe o arquivo BaixoRig-Windows ou BaixoRig-macOS no final da página da execução.

### Opção 2: no seu computador
Instale CMake, Git e o Visual Studio com "Desenvolvimento para desktop com C++"
(Windows) ou o Xcode (Mac). Nesta pasta:

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

O resultado fica em build/BaixoRig_artefacts/Release/VST3/.

## Instalação
Copie a pasta BaixoRig.vst3 para:
- Windows: C:\Program Files\Common Files\VST3\
- Mac: ~/Library/Audio/Plug-Ins/VST3/

Depois faça o programa (DAW) procurar plugins novamente.
No Mac, um plugin não assinado pode ser bloqueado. No Terminal:

    xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/BaixoRig.vst3

## Para começar
- Abaixe o volume antes do primeiro teste.
- Ajuste o Input do compressor até soar firme e compense no Output.
- Drive desligado por padrão; "Blend" mistura o som sujo, os graves ficam limpos.
- Bloco "IR do usuário": clique em "Carregar IR..." e escolha um WAV ou AIFF.
  Enquanto estiver ligado, ele substitui a caixa simulada. O arquivo precisa
  continuar no mesmo lugar para o projeto reabrir com ele.

## Licença
O plugin usa o JUCE 8, que tem licença própria (AGPLv3 ou comercial).
Para distribuir ou vender, confira os termos em juce.com.
