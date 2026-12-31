# FlameRobin - fork SINPROD

Fork de https://github.com/mariuz/flamerobin (licenca MIT, ver `LICENSE`) mantido
pela organizacao admlsinprod para consulta e administracao de bancos Firebird
(sinpdados, BASESQL, base de clientes).

## Branches e remotos

| Remoto | URL | Uso |
|---|---|---|
| `origin` | https://github.com/admlsinprod/flamerobin | nosso fork |
| `upstream` | https://github.com/mariuz/flamerobin | projeto original |

- `master`: espelho do upstream. Nao receber commit proprio.
- `sinprod`: branch de trabalho, com os ajustes da SINPROD.
- Ajustes de interesse geral: branch a partir de `master`, PR para o upstream.

Trazer novidades do upstream:

```bash
git fetch upstream
git checkout master && git merge --ff-only upstream/master && git push origin master
git checkout sinprod && git merge master
```

## Build no Windows (resumo)

Detalhes completos em `BUILD.md`. Requisitos: Visual Studio 2022 (C++), CMake 3.18+,
Git. As dependencias (wxWidgets, Boost, cliente Firebird 5.0.x, fb-cpp) vem do vcpkg
em modo manifest.

```cmd
git clone --recursive https://github.com/admlsinprod/flamerobin.git
cd flamerobin
git checkout sinprod
git clone https://github.com/microsoft/vcpkg vcpkg
vcpkg\bootstrap-vcpkg.bat
cmake -S . -B build -A x64
cmake --build build --config Release
```

A primeira configuracao compila as dependencias e demora. Sempre usar diretorio
`build` limpo ao reconfigurar. Se faltar o pacote `fb-cpp`, o toolchain do vcpkg nao
foi ativado (ver "Troubleshooting" no `BUILD.md`).

## Versao de teste de uma task

Push numa branch `SINPROD-*` dispara `.github/workflows/sinprod-task-build.yml`: compila,
roda os testes da task e publica o zip como **pre-release** (`task-SINPROD-XXXX-...`), sem
marcar "Latest". O release oficial continua saindo so do push na `sinprod`. Cada branch
guarda os 3 pre-releases mais recentes.

## Abas de SQL salvas por base (SINPROD-9240)

- "Execute SQL statements" abre o SQL Editor com as abas da base. Cada aba e um arquivo
  `.sql` (UTF-8) em `<user home>\queries\<id da base>\` (`%LOCALAPPDATA%\flamerobin` por
  padrao), com ordem e aba ativa em `_tabs.txt`. O id e o `<id>` da base no
  `fr_databases.conf`, o mesmo do historico.
- O texto e salvo sozinho 1,5 s depois de parar de digitar, ao trocar de aba, ao trocar de
  base no seletor da barra e ao fechar a janela. Ctrl+S salva na hora; "Save as" continua
  gravando um `.sql` avulso.
- Uma janela por base: o menu reabre a janela que ja tem as abas. Outra instancia do
  FlameRobin com a mesma base aberta recebe aviso e abre o editor sem abas.
- Ao trocar de aba a grade de resultado e limpa (a transacao aberta continua como esta).
- Trocar de base no seletor conecta a base nova antes; se falhar, a janela fica como estava.
- Fechar aba pede confirmacao e move o arquivo para `_closed\` (recuperavel).
- Abas do IBExpert: botao direito na barra de abas > "Import tabs from folder..." e escolher
  a pasta com os `.sql` da base (arquivo que nao e UTF-8 valido e lido como Windows-1252).
- Desligar: Preferences > SQL Editor > "Keep the queries of each database in saved tabs".
- Implementacao: `src/core/SavedQueryStore` (disco, com teste `saved_query_store_test`) e
  `src/gui/SqlQueryTabs` (barra de abas; um documento do Scintilla por aba).

## Pendencias de validacao (nada disso foi testado ainda)

- Conectar na sinpdados e na BASESQL (Firebird 5, `192.168.0.151`).
- Comportamento com SQL Dialect 1 (a base do SINPROD usa Dialect 1).
- Charset/acentuacao (WIN1252) em consultas e resultados.
- Definir onde publicar o executavel para o time.
