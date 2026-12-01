# Port LT716 (Telink TLSR8232)

Ciclo principale (`core/system`), driver Telink (`lib/*/*.c`), `Makefile`, `bundle.ini` e
`diag.ini` dell'LT716, importati da `lt716/firmware/morseos` a `e3709b7` con la loro storia.

**Non ancora costruito da qui.** Il firmware dell'LT716 si costruisce ancora dalla copia in
`lt716` con `lt716/firmware/build.sh morseos`. Per passare a questo repository serve: submodule in
`lt716`, `build.sh` che monti tutto il repository nell'albero dell'SDK e lanci
`tools/bundle.py --port ports/lt716`, e il Makefile con i sorgenti presi da `../..`.
