# MorseOS: emulatore

Fa girare su PC il codice vero di MorseOS (la parte portabile in cima al repository), con la band a
schermo, il quadrante e il tasto touch. Serve a scrivere e vedere una funzione prima di portarla sui
dispositivi.

```shell
sudo apt install build-essential python3 libgtk-3-dev   # se mancano
cd ports/emulator
make run
```

## Comandi

- **Tasto touch**: tieni premuto `SPAZIO`, oppure clicca il cerchio sotto lo schermo. Il tempo di
  pressione conta come sulla band.
- **Accesso al menu**: scrivi `TAN` (`- .- -.`), a mano o con il pulsante "Digita TAN".
- **Menu**: tocco breve passa al riquadro successivo, tieni premuto per aprire.
- **Pannello laterale**: velocità Morse, testo digitato in automatico, ora, batteria, Bluetooth,
  notifiche e "trova la band". Il log mostra gli stessi eventi di `lt716 dumper touchlog`.

Opzioni: `--scale N`, `--lcd LxA`, `--no-time`, `--script FILE`, `--headless`.

`make test` esegue lo scenario `tests/smoke.emu` e salva le schermate in `build/shots`.

## Come è fatto

È un port come gli altri: `tools/bundle.py --port .` stende questa cartella sopra il codice
portabile.

| Percorso | Cosa |
|---|---|
| `core/system/system_emu.c` | il ciclo principale, senza radio |
| `lib/display`, `lib/battery`, `lib/i2cprobe` (`*_emu.c`), `lib/fitpro` | sostituti dell'hardware, con l'interfaccia degli header in `../../lib` |
| `emulator/` | orologio, finestra GTK, script, finti header dell'SDK Telink |

Un'app nuova va in `apps/<nome>/` in cima al repository; qui basta aggiungerla a `bundle.ini`. Se
usa una libreria hardware senza sostituto, serve prima il suo `lib/<nome>/<nome>_emu.c` qui.

## Cosa non emula

Il fatto che una funzione giri qui **non** dice che sia sicura da installare: vedi
`docs/INCIDENTE-0.5.5.md`.

- Niente SDK, radio, watchdog o gestione energetica: un blocco dentro una funzione di libreria
  come quello della 0.5.5 qui non si vede.
- L'orologio non resta indietro durante la sospensione, a differenza della band.
- Il pannello si aggiorna all'istante: la velocità SPI e gli eventuali lampi non sono riprodotti.
- Il sensore HRS3300 è un risultato fisso, e l'aggiornatore è solo una riga nel log.
