# MorseOS

Sistema per braccialetti economici con un solo tasto touch: si usa scrivendo in Morse (`TAN` apre
il menu), con quadrante, app e strumenti scelti a build time da un manifesto.

Questo repository è la **sorgente unica** del codice di MorseOS. I repository dei dispositivi
(`phyplus` per il Fit-Here, `lt716` per l'LT716) restano il posto per manutenzione, OTA, dump e
documentazione dell'hardware, e prendono MorseOS da qui come submodule.

## Struttura

| Percorso | Cosa |
|---|---|
| `core/ui` | interfaccia: menu, tasto, decodifica Morse a schermo, tutor |
| `apps/` | app (quadrante, info, pratica, luce, battito, ...), ognuna con `module.ini` |
| `lib/` | librerie portabili (`morse`, `font`, `aafont`, `icons`, `rtc`, `alarms`, `fitpro`, ...) e gli header delle interfacce hardware (`display/st7735.h`, `battery/battery.h`, ...) |
| `tools/bundle.py` | dal manifesto (`bundle.ini`) ai sorgenti, `bundle.h` e tabella delle app |
| `tools/mkassets.py` | font antialiasing e icone (`*_data.h`, `clock_font.h`) |
| `ports/<dispositivo>/` | ciò che dipende dal chip: ciclo principale, driver, Makefile, manifesto |
| `docs/` | idee e roadmap (`IDEE.md`), l'incidente della 0.5.5 da tenere a mente |

Un port ha la stessa struttura `core/ lib/ apps/` e si stende sopra la radice
(`tools/bundle.py --port ports/<nome>`): un modulo del port completa o sostituisce quello omonimo.

## Port

| Port | Chip | Stato | Build |
|---|---|---|---|
| `ports/fit-here` | PhyPlus PHY62xx (Fit-Here, `FH-MOS`) | in uso | da `phyplus`: `firmware/build.sh morseos` (SDK e-lab in Docker) |
| `ports/emulator` | PC, GTK | in uso | `cd ports/emulator && make run` / `make test` |
| `ports/lt716` | Telink TLSR8232 (LT716) | **copia**, non ancora costruito da qui | ancora da `lt716/firmware/build.sh morseos` |

## Regole

- Il codice portabile si cambia **qui**, poi si aggiorna il submodule nel repository del
  dispositivo.
- Finché `lt716` non passa al submodule, la sua `firmware/morseos` è una seconda copia: le
  modifiche fatte lì vanno riportate qui (l'import parte da `lt716` `e3709b7`, ogni commit importato
  ha il trailer `lt716-commit:`).
- Un'app che gira nell'emulatore **non** è per questo sicura da installare: vedi
  `docs/INCIDENTE-0.5.5.md` e le regole di sicurezza nel repository del dispositivo prima di ogni
  OTA.
