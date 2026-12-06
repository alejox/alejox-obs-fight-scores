# AC Fight Scores

Plugin nativo para OBS Studio que muestra **las peleas de UFC en vivo**: el marcador de la pelea con las fotos y banderas de cada peleador, el cara a cara, la cartelera completa, los momentos de cada round y la cuenta regresiva al próximo evento. Pensado para directos de reacción: tu audiencia sigue la velada con datos, sin transmitir la imagen.

[English](README.en.md)

## Funciones

- **Organización → Pelea**: UFC y PFL. La lista agrupa las peleas por evento, con la estelar primero.
- **En vivo ahora**: «🔴 En vivo ahora (todas las organizaciones)» lista solo las peleas que se están disputando, también entre rounds.
- **Pelea fija o automática**: elige una pelea, o «Automático» para seguir la cartelera: la pelea en curso y, al terminar, la siguiente; tras la estelar, su resultado durante unas horas y luego el próximo evento.
- **5 fuentes**, cada una por separado en «Fuentes → +»:
  - **UFC · Marcador de la pelea**: 6 diseños (Clásico, Estadio, Choque, Tarjeta, Flotante y Limpio), con esquina roja y azul, round y reloj («ROUND 2 · 3:12», «DESCANSO») y el resultado («KO/TKO · R2 · 4:58»).
  - **UFC · Cara a cara**: los dos peleadores con foto, bandera, país y récord, la categoría y los rounds; al final, el ganador y cómo ganó.
  - **UFC · Cartelera**: todas las peleas del evento con categoría, hora o resultado; estelar y coestelar marcadas.
  - **UFC · Momentos de la pelea**: derribos, takedowns e intentos de sumisión de cada round, en español, con sus contadores.
  - **UFC · Próximo evento**: nombre, fecha, cuenta regresiva y la pelea estelar con sus fotos.
- **Fuentes conectadas**: con la casilla «Conectar con las demás fuentes de peleas», al cambiar la pelea en una fuente cambian todas.
- **Dock de repeticiones** (**Ver → Paneles → UFC · Repeticiones**): vuelve a cualquier momento de la pelea (derribos, takedowns, intentos de sumisión, inicio y fin de cada round, el final) y el Marcador y los Momentos de la pelea conectados vuelven a ese momento con el round de entonces y la marca «REPETICIÓN · R2». Botones primero, anterior, repetir, siguiente y «VIVO»; barra de rounds con los momentos clave (clic en un round); filtros Todos, Derribos, Takedowns y Sumisiones; repetición automática de cada derribo e intento de sumisión (vuelve al vivo a los 12 s); atajos de teclado en **Ajustes → Atajos**; y el botón para apoyar en Ko-fi. El proveedor de datos no da el reloj de cada momento, así que se ubican por round.
- **Se actualiza solo**: al abrir OBS revisa si hay versión nueva, muestra sus novedades y la instala al reiniciar. También en **Herramientas → AC Fight Scores: Buscar actualizaciones**.

## Instalación

Descarga el archivo de tu sistema desde [Releases](https://github.com/alejox/alejox-obs-fight-scores/releases) y sigue `INSTALL.txt`:

- **Windows**: cierra OBS y extrae la carpeta `obs-fight-scores` en `C:\ProgramData\obs-studio\plugins\`.
- **macOS** (Apple Silicon, macOS 13+): cierra OBS y copia `obs-fight-scores.plugin` en `~/Library/Application Support/obs-studio/plugins/`. No está notarizado: si macOS lo bloquea, ejecuta `xattr -dr com.apple.quarantine ~/Library/Application\ Support/obs-studio/plugins/obs-fight-scores.plugin`.
- **Linux**: `tar -xzf obs-fight-scores-*-linux-x86_64.tar.gz -C ~/.config/obs-studio/plugins`

Luego en OBS: **Fuentes → + → UFC · …**.

## Datos

Peleadores, fotos, banderas, récords, horarios, resultados y el registro de cada round vienen de la API pública de ESPN. No necesita clave ni cuenta. Es una API no oficial: si cambia, el plugin puede dejar de leer peleas hasta una actualización.

ESPN no publica estadísticas de golpes por pelea, así que no hay conteo de golpes; los momentos son los que registra ESPN (derribos, takedowns, intentos de sumisión). En la PFL ESPN da peleadores y ganador, pero no el método ni los momentos: el resultado aparece como «FINAL». Boxeo, Bellator y otras organizaciones no tienen datos utilizables en ESPN.

## Compilar

Igual que los demás plugins de alejox (plantilla obs-plugintemplate):

```bash
cmake --preset linux-x86_64        # o windows-x64 / macos
cmake --build --preset linux-x86_64
```

Tests del núcleo (sin OBS ni Qt):

```bash
cmake -S tests -B build_tests
cmake --build build_tests
ctest --test-dir build_tests --output-on-failure
```

## Publicar una versión

1. Agrega la sección `## <versión>` a `CHANGELOG.md` (con `### Español` y `### English`): es lo que el aviso de actualización muestra.
2. Sube la versión en `buildspec.json` y súbelo a `main`. El workflow **Release** compila Windows, macOS y Linux y publica la Release `v<versión>`.

¿Te sirve? [Invítame un café en Ko-fi](https://ko-fi.com/alejoxcode).

Licencia GPL-2.0, como OBS Studio.
