# Calculadora de Parcelas - versao Windows (.exe)
# Reaproveita a mesma tela do aplicativo Android (app/src/main/assets/index.html),
# embutida no executavel pelo PyInstaller, numa janela do tamanho aproximado
# da Calculadora padrao do Windows. Usa o Edge WebView2 ja presente no
# Windows 10/11 atraves do pywebview. Sem internet e sem servidor.
import os
import sys

import webview

# Ajustes so para a janela do Windows: abas legiveis em ~350px de largura
# e suporte ao teclado fisico (digitos, virgula, operadores, Enter, etc.),
# clicando nos mesmos botoes virtuais da tela.
INJECAO = """
<style>
    .aba { font-size: 0.8rem; padding: 9px 0; }
    button { cursor: pointer; }
    .btn-tecla:hover { filter: brightness(1.25); }
    .aba:hover { filter: brightness(1.25); }
    /* Windows: sem teclado virtual em Parcelas e Desconto (digita no
       teclado fisico); a tabela de resultados ocupa o espaco todo. */
    #tecladoParcelas, #tecladoDesconto { display: none; }
    .header label { font-size: 1rem; }
    .header input { font-size: 2rem; padding: 10px 8px; }
    .tabela-header { font-size: 1rem; padding: 8px 0; }
    .linha { font-size: 1.3rem; }
    .linha.resumo { font-size: 1.1rem; }
    .linha.resumo.final { font-size: 1.3rem; }
</style>
<script>
document.addEventListener('keydown', function (e) {
    var painel = document.querySelector('.painel.ativo');
    if (!painel) return;
    // Tab alterna entre valor e desconto na aba Desconto
    if (e.key === 'Tab' && painel.id === 'painelDesconto') {
        e.preventDefault();
        var atual = document.getElementById('descontoInput').classList.contains('selecionado');
        selecionarCampoDesconto(atual ? 'valor' : 'desconto');
        return;
    }
    var mapa = {
        'Backspace': '\\u232b', 'Delete': 'C', 'Escape': 'C',
        ',': ',', '.': ',', '+': '+', '-': '\\u2212',
        '*': '\\u00d7', 'x': '\\u00d7', '/': '\\u00f7',
        '%': '%', 'Enter': '=', '=': '='
    };
    var alvo = /^[0-9]$/.test(e.key) ? e.key : mapa[e.key];
    if (!alvo) return;
    var botoes = painel.querySelectorAll('button');
    for (var i = 0; i < botoes.length; i++) {
        if (botoes[i].textContent.trim() === alvo) {
            e.preventDefault();
            botoes[i].click();
            return;
        }
    }
});
</script>
"""


def caminho_html():
    # No .exe (PyInstaller --onefile) os arquivos embutidos ficam em _MEIPASS;
    # rodando do codigo-fonte, o HTML fica na pasta do app Android.
    base = getattr(sys, "_MEIPASS", None)
    if base:
        return os.path.join(base, "index.html")
    aqui = os.path.dirname(os.path.abspath(__file__))
    return os.path.join(aqui, "..", "app", "src", "main", "assets", "index.html")


def main():
    with open(caminho_html(), encoding="utf-8") as f:
        html = f.read()
    html = html.replace("</head>", INJECAO + "</head>", 1)

    # Historico salvo no aparelho: perfil do WebView2 fora do modo privado,
    # guardado na pasta de dados do usuario.
    dados = os.path.join(
        os.environ.get("APPDATA", os.path.expanduser("~")),
        "CalculadoraParcelas",
    )
    os.makedirs(dados, exist_ok=True)

    webview.create_window(
        "Calculadora de Parcelas",
        html=html,
        width=340,
        height=540,
        min_size=(300, 460),
        resizable=True,
        background_color="#111111",
    )
    webview.start(private_mode=False, storage_path=dados)


if __name__ == "__main__":
    main()
