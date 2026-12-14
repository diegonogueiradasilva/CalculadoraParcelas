# Calculadora de Parcelas

Aplicativo Android da calculadora de parcelas, com quatro abas:

- **Parcelas**: digite o valor no teclado virtual próprio (sem abrir o teclado do celular) e veja o preço com 10% OFF e as parcelas de 2x até 10x.
- **Desconto**: informe o valor e o desconto em porcentagem e veja o valor original, o desconto, o valor final e as 10 divisões (à vista e de 2x até 10x) calculadas sobre o valor final, tudo visível sem rolar a tela.
- **Calculadora**: calculadora normal igual às de celular, em tela cheia, com soma, subtração, multiplicação, divisão, porcentagem e vírgula.
- **Histórico**: print automático de cada cálculo feito em qualquer aba, salvo no aparelho, com data e hora.

- Funciona sem internet e sem servidor: a página original vai embutida no aplicativo.
- Sem permissões.
- Tela cheia em retrato, layout responsivo para qualquer celular, visual escuro com azul e verde, igual ao original.

## Baixar

O APK pronto fica na página de releases deste repositório.

## Compilar

O APK é compilado pelo GitHub Actions (workflow "Build APK"), que publica a release com o APK para baixar.

## Versão para GameHub (Wine)

A release `v1.3-gamehub` traz um `.exe` nativo Win32 leve, feito para rodar no GameHub (emulador de Windows no Android) e no Winlator, sem WebView2. No GameHub do site oficial, importe como jogo/programa local escolhendo o `.exe`. O histórico fica salvo em `historico.txt` ao lado do executável. Código em `gamehub/calculadora.c`, compilado pelo workflow "Build GameHub EXE".
