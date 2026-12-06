# Changelog

Each `## <version>` section becomes the description of that release, and the plugin's updater shows
its items before installing (the Spanish ones when OBS is in Spanish, the English ones otherwise).

## 0.2.0

### Español

- **Nuevo:** dock «UFC · Repeticiones» (Ver → Paneles). Vuelve a cualquier momento de la pelea: el Marcador de la pelea y los Momentos de la pelea conectados vuelven a ese instante, con el round de entonces, sus contadores y la marca «REPETICIÓN · R2».
- Botones: primer momento, anterior, **repetir**, siguiente y **VIVO** para volver a la pelea. Cada momento de la lista se repite con un clic, y en la barra de rounds (con los derribos, takedowns e intentos de sumisión marcados) un clic repite el momento más cercano.
- Filtros Todos, Derribos, Takedowns y Sumisiones.
- **Repetir los derribos e intentos de sumisión automáticamente:** cuando llega uno, las fuentes vuelven a ese momento y a los 12 segundos regresan al vivo.
- La marca «REPETICIÓN» en las fuentes se puede apagar.
- Atajos de teclado para primero, anterior, repetir, siguiente y vivo en Ajustes → Atajos.
- Botón «Apoyar en Ko-fi» en el dock: el plugin sigue siendo gratis y completo.
- El proveedor de datos no da el reloj de cada momento, así que la repetición los ubica por round.

### English

- **New:** "UFC · Replays" dock (View → Docks). Go back to any moment of the fight: the linked Fight scoreboard and Fight moments go back to it, with the round it fell in, the counters as they stood and a "REPLAY · R2" mark.
- Buttons: first moment, previous, **replay**, next and **LIVE** to return to the fight. Any moment in the list replays with a click, and on the round bar (knockdowns, takedowns and submission attempts marked) a click replays the nearest moment.
- All, Knockdowns, Takedowns and Submissions filters.
- **Replay knockdowns and submission attempts automatically:** when one comes in, the sources go back to it and return to live after 12 seconds.
- The "REPLAY" mark on the sources can be turned off.
- Hotkeys for first, previous, replay, next and live in Settings → Hotkeys.
- "Support on Ko-fi" button in the dock: the plugin stays free and complete.
- The data provider gives no clock per moment, so replays place moments by round.

## 0.1.0

### Español

- **Primera versión.** Peleas de UFC y PFL en vivo en OBS, agrupadas por evento, más «🔴 En vivo ahora (todas las organizaciones)».
- **5 fuentes:** Marcador de la pelea (6 diseños), Cara a cara, Cartelera, Momentos de la pelea y Próximo evento con cuenta regresiva.
- **Automático sigue la cartelera:** la pelea en curso y, al terminar, la siguiente.
- **Fuentes conectadas:** al cambiar la pelea en una fuente cambian todas las conectadas.
- Se actualiza solo y muestra las novedades de cada versión.

### English

- **First release.** Live UFC and PFL fights in OBS, grouped by event, plus "🔴 Live now (all organizations)".
- **5 sources:** Fight scoreboard (6 designs), Face-off, Fight card, Fight moments and Next event with a countdown.
- **Automatic follows the card:** the fight on now and, once it ends, the next one.
- **Linked sources:** change the fight in one source and every linked one follows.
- Updates itself and shows what each version brings.
