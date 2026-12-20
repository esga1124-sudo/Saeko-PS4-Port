# FORMATS.md — Formatos y empaquetado de SAEKO (análisis de `saeko.exe`)

> **Última actualización:** 2026-12-17 (Proyecto completo y blindado para PS4 real: todos los modos implementados en `src/`, fuentes CJK/KR integradas, trofeos `trophy00.trp` validados con 0 errores en `orbis-pub-trp.exe` y empaquetado final en `SaekoPS4.pkg`).
>
> Documento generado siguiendo la **regla 3.5** de `AGENTS.md`: antes de escribir
> lógica de juego se inspeccionó `original/` con herramientas propias y se
> documentó el formato exacto de textos, diálogos, sprites y audio.
>
> Herramientas que producen estos datos: [`tools/extract_assets.py`](extract_assets.py),
> [`tools/prepare_assets.py`](prepare_assets.py) y [`tools/analyze_scripts.py`](analyze_scripts.py).
> Salidas: `extracted_assets/` (árbol `full_cmp/…`), `assets/full_cmp/…`,
> `tools/assets_report.json` y `tools/scripts_report.json`.

---

## 0. Ficha del binario analizado

| Campo | Valor |
|---|---|
| Fichero | `original/saeko.exe` (en disco aparece como `Original/`) |
| Tamaño | 70 351 872 bytes (67,1 MiB) |
| SHA-256 | `A2233CBD6590CFCB3ADC07802DB861D7DDC6F0A8EC7D090017B5228A14EA430F` |
| Formato | PE32+ (x86-64), `ImageBase = 0x400000`, `SizeOfImage = 0x4371000` |
| Entry point RVA | `0x78380` |
| Runtime | Go **1.23.2**, módulo `github.com` |
| Motor | Ebitengine **v2.8.6** (`github.com`) |
| Audio | `github.com` v3.3.2 |
| Física minijuego | `github.com` |
| Fuente de texto | `github.com` (bitmap integrado, **sin TTF/OTF**) |
| Dependencias | 26 módulos (Go build info embebida) |
| Compañía | SAFE HAVN STUDIO |

Secciones PE relevantes (16 en total, incluidas `.zdebug_*` con DWARF comprimido):

| Sección | RVA | VSize | Raw ptr | Raw size | Contenido |
|---|---|---|---|---|---|
| `.text` | `0x1000` | `0x495a8e` | `0x600` | `0x495c00` | Código |
| `.rdata` | `0x497000` | `0x38b3140` | `0x496200` | `0x38b3200` | Nombres embed + **datos de assets** |
| `.data` | `0x3d4b000` | `0x13a3a0` | `0x3d49400` | `0xe9a00` | Variables Go / BSS |
| `.rsrc` | `0x4368000` | `0x8db8` | `0x430ee00` | `0x8e00` | Recursos Win32 (icono) |

> El ejecutable depende de `steam_api64.dll` (DRM vía `game/platform.IsDRMSucceeded`).
> El port para PS4 **no** carga ni emula Steam: ese paso se omitió en `src/`.

---

## 1. Cómo están empaquetados los assets

No existe carpeta externa de recursos: **todo va dentro del `.exe`** mediante
`//go:embed` sobre un `embed.FS`. El árbol embebido se llama `full_cmp/`.

### 1.1 Estructura que genera el compilador de Go

1. Las **rutas** (`full_cmp/images/...`, `full_cmp/scripts/...`) se concatenan
   como literales de cadena en `.rdata`, sin separador NUL.
2. Los **bytes de cada fichero** se depositan en `.rdata` (desde `~0x616d01`
   hasta el final de la sección) y, en algún caso, en `.data`.
3. Una **tabla de registros** `embed.file` en `.rdata` (zona `~0x39f0000`–`0x3a3c000`)
   empareja cada nombre con sus datos:

```text
struct embed.file {   // 48 bytes en memoria (amd64)
    name  string;      // +0  : uintptr ptr, int len
    data  string;      // +16 : uintptr ptr, int len
    hash  [16]byte;    // +32
}

1.2 Algoritmo de localización (implementado en tools/extract_assets.py)

1. Parsear cabeceras PE y resolver RVA ↔ offset por sección.
2. Localizar la magia \xff Go buildinf: → versión de Go, módulo y deps.
3. Buscar todas las apariciones de full_cmp/ y guardar su VA como
candidatos a inicio de nombre (5 534 apariciones, 6 blobs; no se puede
trocear por longitudes porque Go intercala otros literales).
4. Escanear .rdata/.data cada 8 bytes buscando un uint64 que sea uno de
esos VA; a partir de ahí leer el nombre real (longitud del registro), el
puntero y la longitud de datos, y validar que todo cae dentro de la imagen.
5. Validar el payload según su extensión (firma + estructura completa) antes de
escribirlo, y extraerlo conservando la ruta original.

1.3 Resultado de la extracción y limpieza


Métrica	Valor
Nombres candidatos (full_cmp/)
	5 534 apariciones
Registros embed.file válidos
	4 597
Assets escritos (extracted_assets/)
	4 597
Assets limpios (assets/full_cmp/)
	4 560 (tras prepare_assets.py) + fuentes CJK/KR
Bytes extraídos
	54 725 087 (52,2 MiB)
Rechazados por validación
	0
Carveados extra (no referenciados por la tabla)
	2

Los dos carveados son: el icono PNG 256×256 dentro de .rsrc (recurso Win32)
y un PNG RGBA 192×128 sin nombre en .data (probable icono de ventana pasado
a ebiten.SetWindowIcon desde un []byte). Se guardan en
extracted_assets/_carved/ como referencia.
Conclusión: el 100 % de los assets con nombre del juego es recuperable;
no hay empaquetado propietario, ni cifrado, ni compresión adicional.

2. Inventario del árbol full_cmp/


Extensión	Ficheros	Bytes	Uso
.png
	3 825	17 052 572	Sprites, fondos, UI, efectos
.json
	349	326 066	Config de escenas, notas de animación, saves
.csv
	343	2 037 129	Guiones, tablas de datos, textos UI
.ogg
	74	35 308 148	Música y efectos (Vorbis)
.rb
	4	743	Restos de desarrollo (Ruby, excluidos en assets/)
.sh
	2	429	Restos de desarrollo (shell, excluidos en assets/)

Distribución por rama:

Rama	Ficheros
full_cmp/images/…
	4 269
full_cmp/scripts/…
	236
full_cmp/fx/…
	42
full_cmp/musics/…
	33
full_cmp/data/…
	17
full_cmp/fonts/…
	Fuentes CJK/KR añadidas manualmente (cjk_font.ttc, kr_font.ttf)

Nomenclatura observada:
• Carpetas de personaje: images/characters/<id>/<emocion>/<id>_NNNN.png
• Escenas “cakes” (composición por capas): images/cakes/<escena>/<capa>/<variante>/<archivo>_NNNN.png
• Notas de animación: note.json en la carpeta de variante.
• Configuración de escena: config.json en la raíz de images/cakes/<escena>/.
• Conteo de frames de personaje: counts.csv en la carpeta de variante.
• Idiomas: scripts/prod/{en,ja,ko,zh-cn,zh-tw}/…

3. Imágenes PNG


3.1 Formatos internos (importante para decodificar en PS4)


Color type	Significado	Ficheros
6
	RGBA	2 264
3
	Paleta	1 174
4
	Gris + alfa	194
2
	RGB	136
0
	Gris	2


Bit depth	Ficheros
8
	2 919
4
	635
2
	213
1
	3

Hay PNG paletizados de 1/2/4 bits (arte pixel): 1 174 ficheros, casi el
31 % del arte. stb_image.h (implementado en src/assets.cpp) los decodifica
directamente a RGBA32 sin requerir libpng externa y crea las SDL_Texture sin copias intermedias.

3.2 Resoluciones

620 resoluciones distintas. Las más frecuentes:

Tamaño	Nº	Uso típico
400×360
	1 107	Cuerpo/cara de personaje en escenas “cakes”
320×180
	401	Fondos de noche, intro, escenas VN
320×240
	286	Sprites varios
260×260
	229	Cut-ins
640×360
	60	Fondos/efectos a 2×
84×44
	48	Iconos de UI
960×540
	46	Efectos y overlays a pantalla completa (20)
1029×600
	33	Dibujo de la habitación (images/room/…)
360×480
	19	Pantalla del móvil
1280×180 / 1259×180 / 1600×180
	1–3	Panorámicas con scroll

La imagen de mayor área es 1029×600 (habitación). No existe ningún PNG de
1280×720 ni 1920×1080: el arte se dibuja escalado dentro de un lienzo lógico
de 1280×720 (ver §7, donde se confirma leyendo la función Layout del binario).
Familia de escalado coherente del arte: 320×180 → 640×360 → 960×540 (×1, ×2, ×3).

3.3 note.json — hoja de animación

json
{"Frames":["normal_0000.png","normal_0001.png","normal_0002.png"],
 "Offsets":{"normal_0000.png":[0,0],"normal_0001.png":[0,0],"normal_0002.png":[0,0]}}

• Frames: orden de reproducción de los PNG de la carpeta; un frame puede
repetirse varias veces (así se codifican pausas y rebotes).
• Offsets: desplazamiento en píxeles de ese frame respecto al origen de la capa.

3.4 config.json — compositor de escena (fase de día)

Estructura por capas y variantes, con orden de dibujado y velocidad:
json
{
  "Layers": [
    { "ID": "bg",      "Variants": [{ "ID": "normal", "Order": 0,    "Speed": 4, "IsLoop": true }] },
    { "ID": "mug",     "Variants": [{ "ID": "normal", "Order": 100,  "Speed": 4, "IsLoop": true }] },
    { "ID": "body",    "Variants": [
        { "ID": "idle",  "Order": 2000, "Speed": 4, "IsLoop": true },
        { "ID": "study", "Order": 2000, "Speed": 4, "IsLoop": true } ] }
  ],
  "Actions": [
    { "ID": "study",    "Variants": { "body": "study", "righthand": "study" } },
    { "ID": "dekopin",  "Variants": { "lefthand": "dekopin" }, "ResetTimeline": true }
  ]
}
• Order = z-order (mayor = delante).
• Speed = FPS de la animación (0 = frame fijo).
• IsLoop = repetir la secuencia.
• Actions agrupa cambios coordinados de varias capas; ResetTimeline reinicia
la animación de la capa al entrar en la acción.
Escenas detectadas: desk-down, desk-up, open, shop-around, shop-up,
shop-down, shore-up, shore-down, title, title-g, prologue,
postend, ending, title-p_suicide, title-p_atonement.

3.5 counts.csv — animación de personajes (fase de noche)

Formato observado de una fila: inicio,cuenta,speed (p. ej. 0,3,2 para
3 frames a 2 FPS). Ejemplos: chio/normal → 0,3,2; akari/smile → 0,6,2;
akari/shadow → 0,1,1.

4. Audio


Campo	Valor
Códec
	Ogg Vorbis (74/74)
Frecuencia
	44 100 Hz (74/74)
Canales
	2 (estéreo)
Streams por fichero
	1
Duración total
	74,0 minutos
Fichero más corto
	fx/sukebo_jump.ogg (0,094 s)
Fichero más largo
	musics/prologue/prologue.ogg (282 s)

Ramas: full_cmp/fx/ (42) y full_cmp/musics/{day,night,title,prologue,intro,…} (33).

4.1 data/musics.csv — tabla de música y bucles

csv
scene,id,name,loop_begins_at,loop_ends_at
preface,noise,Can I include this song to the soundtrack?,0,30.000
title,title,Under Your Glance (Title Mix),0,116.8
prologue,prologue,Boy Meets Big Girl,44.308,251.077
day,first,Happy New Life,80.000,167.273
loop_begins_at / loop_ends_at están en segundos. El comando de guion
play <scene> <id> selecciona la pista por esa clave.
Implementación en PS4 (src/assets.cpp): decodificación mediante stb_vorbis.c
y reproducción sobre SDL_OpenAudioDevice, gestionando el salto de bucle
loop_ends_at → loop_begins_at por muestras PCM (con límite de seguridad en el callback de audio).

5. Guiones y diálogos (CSV)


5.1 Codificación

• UTF-8 sin BOM, finales de línea CRLF, comillas CSV estándar.
• Los textos pueden contener \n dentro de una celda (salto de línea del
cuadro de diálogo).
• Hay filas de comentario que empiezan por # (472 filas).
• Indentación significativa: las filas con espacios iniciales (3 226)
pertenecen al bloque if/else en curso.

5.2 Estructura de una fila

Cada fila es un comando: la columna 0 es el token, el resto son argumentos.
Las líneas de diálogo son [hablante, texto].
csv
skit,1
play,day,first
bg,black
m,I wake up in darkness.
rin,(Something hard is pushing against my head...)
bg,room,fade,in
if,663,flag,2_last_kina,1
    show,taki,surprised
    s,angry,...That so?
else,663
    m,(...)
end,663
speakers.csv define colores y nombres de hablante:

id	nombre	RGB
m
	(protagonista/monólogo)	255,255,255
center
	(texto centrado)	255,255,255
rin
	Rin	251,255,196
moko
	Moko	33,174,205
taki
	Taki	57,74,247
chio
	Chio	90,197,28
saeko
	Saeko	255,20,30
…
	(16 en total, incl. radio, debug)	


5.3 Comandos observados (especificación cerrada sobre assets/full_cmp/)

Verificados con tools/analyze_scripts.py sobre los
136 guiones reales de producción en los 5 idiomas (en, ja, ko,
zh-cn, zh-tw; informe en tools/scripts_report.json):

Token	Apariciones	Aridades (cols)	Parámetros / Valores observados
<hablante>
	16 894	2	<id_hablante>,<texto> (rin, m, chio, kina, yui, saeko, akari, shimon, clara, kazu, moko, maru, taki, center, radio)
show
	5 259	1 / 3 / 5	show (ocultar); show,<char>,<expr>; show,<c1>,<e1>,<c2>,<e2> (46 expresiones)
s
	2 215	3	s,<expr_o_vacio>,<texto> (29 expresiones de Saeko, incl. "")
label
	1 445	3 / 4	label,<skit_o_id>,<clave>[,<extra>] (yes, nop, other, personaje, objeto…)
skit
	1 140	2	skit,<id> (79 IDs: 1..13, 2a, 6yui, etc.)
action
	1 135	1 / 2	action / action, (limpiar); action,[...]
pose
	1 015	2 / 3 / 4	pose,<expr_o_vacio>,<pose>[,<variante>] (normal, pinch, black, covermouth, pick, etc.)
allow
	970	2 / 3	allow,<opciones_pipe>,<esperadas_pipe> (p. ej. allow,yes|nop,...)
jump
	945	2	jump,<destino> (next, back, origin o ID de label/skit)
wait
	774	2 / 3	wait,<segundos> o wait,<expr_o_vacio>,<segundos> (1..4)
play
	700	1 / 3	play (detener música) o play,<scene>,<id>
flash
	619	1	flash (destello de pantalla)
cutin
	600	1 / 2	cutin (ocultar) o cutin,<nombre> (51 cut-ins)
q
	565	3	q,<opciones_pipe>,<correctas_pipe> (pregunta interactiva)
interrupt
	389	2	interrupt,<evento> (swallow, eat, shift, open_sliding_in, gameover, lick, etc.)
bg
	385	2 / 4	bg,<room|black|...>
cake
	380	2	cake,<escena> (desk-up, desk-down, shop-up, shop-down, shop-around, shore-up, shore-down, ending, postend, prologue)
if
	305	3 / 4 / 5	if,<id>,<cond>,<arg1>[,<arg2>] (survived, talked_to, flag, killed, first_time, has_object)
end
	305	2	end,<id> (cierre de bloque if, 100 % emparejado)
else
	295	2	else,<id> (rama alternativa de if)
item
	220	3	item,<add|remove>,<id>
goto
	185	2 / 3 / 4	goto,<modo>[,<nombre>[,<variante>]] (night, midnight, day, endroll, basic, preface)
slide
	150	2 / 3 / 4	slide,<reset|...>
fx
	135	2	fx,<nombre> (swallow, call_vibe, call_receive, call_end, squeeze, squeeze_clara, kina_jumpscare, postend_*)
survivor
	130	3	survivor,<add|remove>,<id>
effect
	125	1	effect
pick
	95	1 / 2	pick o pick,face-first
health
	95	3	health,<char_id>,<delta> (-20, -15, -10, -5, +10)
select
	75	1	select
achieve
	75	2	achieve,<LOGRO_ID> (20 trofeos PS4 mapeados en trophy_system.cpp)
object
	75	3 / 4	object,add,<object_id>[,<variante>]
know
	70	2	know,<char_id>
open
	70	1	open
dead
	50	1	dead
letter
	50	3	letter,<karaoke|...>
judge
	40	1	judge
misc
	40	3	misc,<desk-scold|...>
layout
	40	2	layout,<full|...>
flag
	30	2 / 3	flag,<nombre>[,<valor>]
cue
	30	1	cue
dsect
	30	2	dsect,<tense|...>
size
	20	2	size,<-1|...>
undead
	15	1	undead
chapter
	15	2	chapter,<1|...>
clear
	15	2	clear,<g|...>
hide
	10	1 / 2	hide o hide,moko
attempt
	10	2	attempt,maru
list
	10	1	list
intro
	10	2	intro,<fecha_localizada>
squeeze
	10	2	squeeze,<atonement|...>
postendbg
	10	1	postendbg
variant
	5	3	variant,maru,clothed
dplay
	5	3	dplay,night,shore
finger
	5	1	finger

Nota: test_ignore aparece 1 vez en en/day_1.csv:118 (test_ignore,2,0, resto de depuración; ignorado en script_engine.cpp).

5.4 Tablas de datos (no son guiones)

Las 13 tablas esperadas existen en los 5 idiomas (en, ja, ko, zh-cn, zh-tw):

Fichero	Columnas	Contenido
items.csv
	id,name,left,top,right,bottom,has_shift_animation,description,speaker_1,statement_1,speaker_2,statement_2,appeal	Objetos del cajón (18)
objects.csv
	id,variant,order,name,condition,description,quote	Coleccionables/logros (10)
faces.csv
	ID,Name,R,G,B,Left,Top,Right,Bottom	Colores y caja de recorte de retratos (11)
speakers.csv
	id,name,red,green,blue	Hablantes y color (16)
news.csv
	id,date,title,body	Periódico del móvil
incoming_calls.csv
	from,emoji,received_at,address,length	Llamadas perdidas
received_box.csv
	id,from,sent_at,address,sub,body	Bandeja de correo
scolds.csv
	reason,quote	Reprimendas de Saeko
candidates.csv
	id,name	Opciones de respuesta
novelpages.csv
	section,from,body	Páginas de novela (intro)
staffs.csv, staffs-stove.csv
	rol,nombre	Créditos
ui.csv
	grupo,clave,texto	Textos de interfaz

Tabla adicional en japonés: ja/sent_box.csv (sent_at,address,sub,body) solo existe en ja/ (no en los otros 4 idiomas).
ui.csv usa placeholders ${item}, ${face}, ${attribute}, ${original},
${new}, ${diff}, ${date}, ${time}, ${scene}, ${variant}. Grupos: confirm, novel, settings,
menu, cellphone, news, day, mail, sukebo, nav, demoend, chapter,
call, night, title, result, intro, dictionary, preface, gameover.
Implementación en PS4 (src/phone_mode.hpp/.cpp): cargador activo para las tablas del móvil (news.csv, incoming_calls.csv, received_box.csv, objects.csv), páginas de novela (novelpages.csv), créditos (staffs.csv, staffs-stove.csv) y textos de interfaz con interpolación de variables (ui.csv).

5.5 Selección de script por escena y resolución de rutas en PS4

• Día: scripts/prod/<lang>/day_<n>.csv (1–7, con day_7g/day_7p).
• Noche: scripts/prod/<lang>/night_<n>.csv y night_<personaje>.csv.
• Básico/intro: scripts/prod/<lang>/basic/*.csv (prologue, chapter1..3, ending_*, postend_*).
• Misceláneo: nightmisc.csv (acciones cortas, p. ej. desk-scold).
• Prototipo: scripts/prototype/… (excluido por prepare_assets.py, no usar).

5.6 Casos borde del parser y reglas de resolución de recursos (crítico para C++)

Hallazgos confirmados al cruzar los guiones reales contra assets/full_cmp/:
1. Bloques if/else/end e indentación:
	• Todos los if/else/end están correctamente emparejados (0 desajustes, 0 if sin cerrar).
	• Sin embargo, hay filas con 4 espacios de indentación fuera de if (p. ej. bajo label en night_1.csv o bajo misc en nightmisc.csv) y 1 caso con 1 espacio (en/day_4.csv:1135, ' show').
	• Regla PS4 (aplicada en script_engine.cpp): el parser hace trim de espacios al token en columna 0 y no depende de la indentación para la lógica de control; usa únicamente if/else/end (por ID) y label/jump/skit.
2. Filas en blanco, comentarios y celdas multilínea:
	• 12 506 filas vacías, 406 filas # comentario y celdas con \n/\r\n embebidos entre comillas RFC 4180.
3. Argumentos vacíos y múltiples valores con |:
	• Comandos como pose,,black, s,,Hey., wait,,2, action, usan cadena vacía "" para mantener el estado anterior o resetear.
	• q, allow y action separan múltiples valores con | (p. ej. action,study|patapata activa varias acciones simultáneamente sobre el cake activo).
4. Resolución de recursos (sin ficheros faltantes reales, pero con rutas especiales):
	• fx,swallow: carpeta fx/swallow/swallow_1.ogg..swallow_7.ogg (7 variantes); el resto de fx,<id> es fx/<id>.ogg.
	• cutin,<nombre>: puede ser PNG único images/cutins/<nombre>.png o carpeta animada images/cutins/<nombre>/ con note.json (37 cut-ins usan carpeta/animación).
	• variant,maru,clothed: las 5 expresiones faltantes en el árbol base de maru (cry, feared, insanefeared, sweatfeared, sweatsurprised) corresponden a su variante/subcarpeta tras variant.
	• play / dplay fuera de musics.csv: 4 pistas usadas en guiones (day,kina_metal, day,openslow, ending,p, night,shore) no figuran en data/musics.csv; el reproductor hace fallback a /app0/assets/full_cmp/musics/<scene>/<id>.ogg sin bucle de rango cuando no estén en musics.csv.
	• goto,<modo>,<arg>: mapea a modo/escena (day/1 → day_1.csv, night/1 → night_1.csv, midnight/<n|today> → minijuego sukebo, endroll/<g|p>, preface).
	• slide: con 4 args mueve personaje (slide,moko,in,right); con 2–3 args mueve/resetea cámara (slide,reset, slide,right,1060).

6. Datos de guardado y configuración (JSON)


6.1 data/initial.json — estado inicial de partida

json
{
  "Inventory": [ { "ID": "ipod", "IsPresent": true }, ... ],
  "Survivors": [ { "ID": "rin", "IsPresent": true, "Appeal": 10, "Health": 30 }, ... ],
  ...
}
Claves de un save completo (data/day2.json, night6.json, …):
Inventory, Survivors, Snapshot, ObjectMap, Progress,
PlayerCharacter, KnownCharacters, Chapter, Scolds, Backlog,
EffectInQueue, Version, SavedAt.

6.2 settings.json (configuración de usuario)

En PS4 el equivalente va a /data/SaekoPS4/settings.json (regla 3.2), implementado en src/save_system.hpp/.cpp mediante escritura atómica (*.json.tmp + rename) junto con /data/SaekoPS4/save_slot0.json para el progreso de GameState (confirm_circle, volúmenes, idioma, velocidad de texto, fondo de diálogo, script_path y skit).

6.3 Minijuego “sukebo” / medianoche

data/sukebo/index.json y normal.json describen niveles de plataformas:
json
{"Height": 184,
 "Platforms": [ {"Segment": 0, "Top": 0, "Bottom": 20}, ... ]}
Con claves Obstacles, Flowers, Papers, Saeko en otros niveles. Usa
colisión 2D y coordenadas de la pantalla del móvil (360×480).
Implementado en PS4 en src/midnight_mode.hpp/.cpp (carga JSON de normal.json/index.json, físicas 2D, coleccionables, 3 vidas, audio fx/sukebo_*.ogg y conexión con goto,midnight,... desde night_mode.cpp y main.cpp).

7. Resolución nativa y sistema de coordenadas


7.1 Evidencia dura: la función Layout

Se localizó la función real del juego descomprimiendo la pclntab de Go y leyendo
sus 320 bytes de código (runtime.pclntab en 0x3a43ac0).
La función compara el ajuste Resolution (cadenas "1280x720", "1920x1080",
"2560x1440") y devuelve el par ancho/alto como tamaño lógico:

Inmediato (hex)	Valor	Cadena asociada
mov eax, 0x500
	1280	1280x720
mov ecx, 0x2d0
	720	1280x720
mov eax, 0x780
	1920	1920x1080
mov ecx, 0x438
	1080	1920x1080
mov eax, 0xa00
	2560	2560x1440
mov ecx, 0x5a0
	1440	2560x1440

Conclusión: en el original, lienzo lógico = resolución seleccionada. No hay
un búfer fijo de 960×540; el juego dibuja directamente a 1280×720 (por defecto).

7.2 Por qué los assets no miden 1280×720

El arte se dibuja escalado dentro de ese lienzo:
• Efectos a pantalla completa: 960×540 (×1,33 al estirarse a 1280×720).
• Fondos de noche e intro: 320×180 (×4).
• Escalera de arte: 320×180 → 640×360 → 960×540 (×1, ×2, ×3).
• Panorámicas de tienda: 1280×180 y 1600×180 (más anchas que el lienzo
para permitir scroll horizontal).
• Imágenes de título: 960×400.
• Habitación: 1029×600 (ligeramente mayor que el lienzo → recorte/zoom).

7.3 Conclusión para main.cpp

cpp
constexpr int ANCHO_NATIVO = 1280;  // lienzo lógico por defecto del original
constexpr int ALTO_NATIVO  = 720;
• Render a 1920×1080 con SDL_WINDOW_FULLSCREEN (y fallback a SDL_WINDOW_FULLSCREEN_DESKTOP) + SDL_RenderSetLogicalSize(1280, 720) → escalado ×1,5.

7.4 Espacios de coordenadas por modo

• Noche (VN): base 320×180 (fondos, personajes), escalada ×4.
• Día (habitación): dibujo de 1029×600; el cajón se compone por capas.
• Medianoche / móvil: página de 360×480; plataformas con nivel de altura
variable (184 px en index.json).
• Efectos/cut-ins: 960×540 y 260×260.

8. Texto y fuentes

• No hay ningún .ttf/.otf embebido en saeko.exe. El original usa una fuente de mapa de bits incluida en el binario.
• Solución implementada (src/text_renderer.hpp/.cpp): renderizador híbrido sin SDL_ttf:
	• Fuente bitmap 8×8 pixel-art propia para ASCII/latino con decodificación UTF-8, normalización de puntuación, ajuste automático de línea (max_width), alineación centrada y sombra.
	• Soporte completo para japonés, coreano y chino (ja, ko, zh-cn, zh-tw) mediante stb_truetype.h cargando assets/full_cmp/fonts/cjk_font.ttc y kr_font.ttf con caché de glifos en VRAM y liberación limpia (TextRenderer::shutdown()).
• ui.csv interpola variables en tiempo de ejecución (${item}, ${face}…).

9. Restos de desarrollo incluidos por error (o a propósito)


Fichero	Contenido
images/resize.sh
	Script ImageMagick del autor (magick … -sample 320x180)
musics/toogg.sh
	Conversión a Ogg
scripts/prototype/{en,ja,zh_cn,zh_tw}/len.rb
	Scripts Ruby de conteo de caracteres

Excluidos de assets/ por tools/prepare_assets.py.

10. Decisiones cerradas e implementación en PS4 (src/)

1. Carga y gestión VRAM (assets.cpp): prepare_assets.py prepara assets/full_cmp/** y src/assets.cpp lee desde /app0/assets/full_cmp/... con caché de texturas limitada (<= 350 entradas) y limpieza explícita en transiciones de escena (main.cpp).
2. PNG (assets.cpp): decodificados con stb_image.h (STBI_NO_SIMD + __builtin_alloca) directamente hacia SDL_Texture RGBA32 sin copias intermedias de superficie.
3. Ogg (assets.cpp): decodificados con stb_vorbis.c a PCM y reproducidos con SDL_OpenAudioDevice, gestionando los rangos de bucle loop_begins_at/loop_ends_at de musics.csv, el fallback directo a archivo y protección contra bucles en el hilo de audio.
4. CSV (csv_parser.hpp/.cpp): parser RFC 4180 propio con soporte para comillas, saltos \n/\r\n embebidos, comentarios # y trim de columna 0.
5. JSON y Guardado (save_system.hpp/.cpp): parser/serializador propio en C++ con escritura atómica (*.tmp + rename) en /data/SaekoPS4/ (settings.json y save_slot0.json).
6. Render por capas (day_mode.hpp/.cpp): compositor de escenas cakes (config.json + note.json, z-order Order, acciones Actions y cajón).
7. Motor VN e intérprete de guiones (script_engine.hpp/.cpp, night_mode.hpp/.cpp): preindexado de skit, label y bloques if/else/end por ID, evaluación de estado y renderizado de diálogos, elecciones, cut-ins, cámara y efectos.
8. Steam: eliminado por completo; sin llamadas ni enlace a steam_api64.
9. Minijuego sukebo / medianoche (midnight_mode.hpp/.cpp): parser JSON de niveles data/sukebo/, físicas 2D en área 360×480 sobre fondo/marco del móvil y transición automática desde/hacia guiones day/night.
10. Móvil y modos auxiliares (phone_mode.hpp/.cpp): renderizado de apps del móvil en 360×480 (news.csv, received_box.csv, incoming_calls.csv, objects.csv), interpolación de textos ui.csv y pantallas de preface, intro (novelpages.csv) y endroll (staffs.csv / staffs-stove.csv).
11. Trofeos nativos PS4 (trophy_system.hpp/.cpp + sce_sys/trophy/trophy00.trp): integración con libSceNpTrophy para los 20 trofeos originales + Platino (NPWR00000_00), respaldada por trophy00.trp validado con 0 errores en orbis-pub-trp.exe (ICON0.PNG 320×176, TROP000.PNG..TROP020.PNG 240×240, puntos base ≥ 950).

11. Reproducibilidad

powershell
# 1. Análisis + extracción completa desde saeko.exe (~20 s, sin dependencias)
python tools/extract_assets.py

# 2. Limpieza y preparación de assets/full_cmp/ + tools/assets_report.json
python tools/prepare_assets.py

# 3. Análisis de los 136 guiones de producción -> tools/scripts_report.json
python tools/analyze_scripts.py

# 4. Compilación, endurecimiento y empaquetado PS4 final (eboot.bin + SaekoPS4.pkg)
powershell -ExecutionPolicy Bypass -File .\build.ps1

Anexo A. Toolchain local y build validado

Verificado sobre C:\OpenOrbis\PS4Toolchain (clang 16.0.6, ld.lld,
create-fself, PkgTool.Core de LibOrbisPkg y orbis-pub-trp.exe).

A.1 Librerías realmente disponibles


Librería	Estado
SDL2, SDL2main, SDL2_image
	Sí (libSDL2*.a)
SDL2_mixer, SDL2_ttf
	No (solo la cabecera SDL_ttf.h)
libpng, libjpeg, zlib, libogg, libvorbis, freetype, harfbuzz
	No
stb_vorbis.c, stb_image.h, stb_truetype.h
	Sí (include/stb/)
libSce* (VideoOut, AudioOut, Pad, UserService, Sysmodule, NpTrophy, …)
	Sí

Consecuencia: el enlazado real usa solo
text
-lc -lkernel -lc++ -lSceUserService -lSceVideoOut -lSceAudioOut
-lScePad -lSceSysmodule -lSceNpTrophy -lSDL2

A.2 Cabeceras de recursos de clang ausentes

clang++.exe -print-resource-dir apunta a …\bin\lib\clang\16, que no existe.
Por eso falla #include <SDL2/SDL.h> (mmintrin.h no encontrado). Solución
aplicada en build.ps1: definir SDL_DISABLE_IMMINTRIN_H,
SDL_DISABLE_MMINTRIN_H, SDL_DISABLE_XMMINTRIN_H, SDL_DISABLE_EMMINTRIN_H
y SDL_DISABLE_PMMINTRIN_H, macros que SDL ofrece para ese caso. Solo afectan a
la detección de CPU de SDL, no al renderizado.

A.3 create-gp4 no sirve para este juego

• Recibe los ficheros en un único argumento -files "…": con 4 560+ assets se
supera el límite de 32 767 caracteres de Windows.
• No recursiona directorios (los trata como ficheros).
• Su <rootdir> es una plantilla fija; PkgTool falla con
Sequence contains no elements si un fichero cuelga de un directorio no
declarado en <rootdir>.
• PkgTool resuelve orig_path relativo a la carpeta del .gp4.
Solución: tools/make_gp4.py genera el XML completo (todas las entradas
<files> y el árbol <rootdir> con todos los directorios padre, incluyendo sce_sys/trophy/trophy00.trp).

A.4 Pipeline validado (build.ps1)

src/*.cpp (main, assets, csv_parser, input, text_renderer, script_engine,
           night_mode, day_mode, midnight_mode, phone_mode, trophy_system, save_system)
  --(clang++)-------> build/obj/*.o
  --(ld.lld)--------> build/SaekoPS4.elf     (3,45 MB)
  --(create-fself)--> build/eboot.bin        (3,01 MB)
sce_sys/param.sfo (tools/make_sfo.py)
sce_sys/icon0.png (tools/make_icon.py, 512x512)
sce_sys/trophy/trophy00.trp + npbind.dat + nptitle.dat (NPWR00000_00, validado en orbis-pub-trp.exe)
build/pkg_root --(tools/make_gp4.py)--> build/pkg_root/SaekoPS4.gp4
              --(PkgTool.Core pkg_build)--> build/SaekoPS4.pkg (~395 MB)
