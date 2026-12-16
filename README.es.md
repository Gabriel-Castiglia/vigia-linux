<p align="center"><img src="assets/icon.svg" width="128" alt="Vigía"></p>

<h1 align="center">Vigía para Linux</h1>
<p align="center"><b>Escribe Markdown en forma visual. Míralo como en GitHub.</b></p>

<p align="center"><a href="README.md">English</a> · <b>Español</b> · <a href="README.ja.md">日本語</a></p>

<p align="center"><img src="docs/images/main_es.png" width="560" alt="El editor visual de Vigía"></p>

Gabriel Castiglia · versión 3.6.7 · GPL-2.0-only

> **Linux de 64 bits (x86-64) con GTK 4.12 o posterior y WebKitGTK para GTK 4** (`libwebkitgtk-6.0`). Hecho para
> Debian 13, Ubuntu 24.04, Linux Mint 22 o más nuevos, en X11 y en Wayland; probado en Linux Mint 22.3 con el
> escritorio Cinnamon (X11), y en Wayland solo en una pantalla virtual (Weston). Otros escritorios, como GNOME y KDE
> Plasma, todavía no se probaron.

Vigía es un visor y editor de Markdown. Da formato con botones —títulos, negrita, listas, tablas, código— y Vigía
escribe las etiquetas de Markdown por ti; o edita el Markdown mismo con una vista previa en vivo al lado. Los
documentos se ven exactamente como en GitHub, con tema claro u oscuro. Un *vigía* es quien hace guardia desde la
torre. Versión para Windows: <https://github.com/Gabriel-Castiglia/vigia-windows> · versión para macOS:
<https://github.com/Gabriel-Castiglia/vigia>. La página del editor es la misma en todas, así que un documento se ve y
se comporta igual. Vigía para Linux está basado en la versión para Windows 3.6.x; lo que esa tiene y esta todavía no
está en [Todavía no en la versión para Linux](#todavía-no-en-la-versión-para-linux).

- **Tres vistas:** el editor visual, el código Markdown con vista previa en vivo y la vista GitHub, de solo lectura
  (`Ctrl+1`, `Ctrl+2`, `Ctrl+3`). Avisos de GitHub, diagramas Mermaid, fórmulas, notas al pie, emoji y tablas que
  se ajustan.
- **Recarga en vivo:** cuando otro programa cambia el archivo abierto, Vigía muestra el texto nuevo al instante, te
  deja donde estabas leyendo y marca lo que cambió durante unos segundos. También sigue a los programas que guardan
  escribiendo un archivo nuevo y renombrándolo sobre el viejo.
- **Respeta tu formato:** al guardar solo cambia lo que editaste, hasta la parte de la línea que tocaste; los fines de
  línea (LF o CRLF), el salto final y el BOM quedan como los tenía el archivo. Los archivos deben estar en UTF-8: uno en
  otra codificación se abre en solo lectura, y *Guardar como* crea una copia en UTF-8.
- **Pestañas**, un **panel de archivos** con favoritos, el **índice** de los títulos y una **búsqueda** en las carpetas
  abiertas.
- **Autoguardado**, recuperación tras un cierre inesperado, ortografía en varios idiomas a la vez y exportación a una
  página HTML autónoma.
- Inglés, español y japonés; tema claro, oscuro o como el sistema, y doce colores.

## Descarga e instalación

- **Paquete Debian:** `vigia_<versión>_amd64.deb` en [Releases](https://github.com/Gabriel-Castiglia/vigia-linux/releases/latest).
  Ábrelo con el instalador de programas de tu escritorio, o:

  ```sh
  sudo apt install ./vigia_3.6.7_amd64.deb
  ```

  Vigía aparece en el menú de aplicaciones (Oficina) y como el comando `vigia`, y se ofrece para abrir los archivos
  `.md`. Arranca en el idioma del escritorio si es español o japonés, y en inglés si no.
- **Para desinstalar:** `sudo apt remove vigia`. Tu configuración en `~/.config/vigia` se conserva.

## Las tres vistas

<p align="center"><img src="docs/images/source_es.png" width="520" alt="La vista Markdown, con la vista previa al lado"></p>

- **Visual** (`Ctrl+1`): el documento con formato. La barra de herramientas y el menú *Formato* agregan títulos,
  negrita, cursiva, tachado, citas, listas, listas de tareas, tablas, imágenes, enlaces y código; Vigía escribe las
  etiquetas.
- **Markdown** (`Ctrl+2`): el texto con sus etiquetas a la izquierda y una vista previa en vivo a la derecha.
- **GitHub** (`Ctrl+3`): de solo lectura, la página exactamente como la va a mostrar GitHub. Los enlaces `[[nombre]]`
  abren el archivo Markdown de ese nombre en las carpetas abiertas, como en una wiki (uno que falta sale en rojo).

En una ventana angosta, los botones que no entran pasan a un menú ⋯ al final de la barra. El selector
*Editar | Solo lectura* (`Ctrl+Mayús+L`) bloquea el texto para que nada cambie por error. Las propiedades
al principio de un archivo (front matter) se muestran como un recuadro plegado y se guardan tal como están escritas.
Las imágenes pueden ser relativas, de otras carpetas (`../`), rutas absolutas, `![[imagen.png|300]]` (Obsidian,
buscada en las carpetas abiertas) o `![alt|300](a.png)`.

<p align="center"><img src="docs/images/preview_dark_es.png" width="520" alt="La vista GitHub con el tema oscuro"></p>

## Pestañas

Varios documentos en una ventana, cada uno con su propio historial de deshacer y su posición: `Ctrl+N` pestaña nueva,
`Ctrl+W` cierra una, `Ctrl+Tab` o `Ctrl+AvPág` cambian, `Ctrl+Mayús+T` reabre la última cerrada. Arrastra una pestaña
para moverla; el botón del medio la cierra; el botón derecho tiene *Cerrar las otras pestañas*, *las de la derecha* y
*todas*. Un clic en el panel de archivos abre una pestaña de paso (el nombre en cursiva) que el siguiente clic
reutiliza; escribir en ella, o un doble clic en la pestaña, la conserva. Con *Archivo → Reabrir las pestañas al
iniciar* el próximo arranque vuelve a abrir los mismos archivos.

## El panel de archivos

Abre una carpeta (*Archivo → Abrir carpeta…*; `Ctrl+Mayús+E` muestra u oculta el panel) y recorre sus archivos
Markdown en un árbol al lado del documento, como en VS Code u Obsidian; varias carpetas a la vez. El panel sigue lo
que otros programas hacen en el disco.

- **Favoritos:** la estrella de un archivo o carpeta lo pone en una lista arriba del panel; con clic derecho lo mueves,
  ordenas la lista o quitas los que ya no existen. *Ver → Archivos recientes en el panel* agrega un bloque RECIENTES.
- **Orden** (el botón de las flechas): como se abrieron, por nombre A → Z o Z → A, o los modificados hace poco
  primero. *Fijar arriba* deja una carpeta primera, y *Archivo → Carpetas al iniciar* elige qué muestra el panel al
  arrancar: las carpetas de la última sesión, ninguna o solo las fijadas.
- **Nuevo archivo Markdown** y **Nueva carpeta** (los dos primeros botones de la barra, o clic derecho en una carpeta),
  **Cambiar nombre** (`F2`) y **Eliminar** (`Supr`) necesitan el árbol desbloqueado: el candado de arriba del panel. Lo
  eliminado va a la Papelera del escritorio; donde no hay (algunas carpetas de red y unidades extraíbles) la pregunta
  avisa que es del todo. Sus pestañas se cierran sin guardar (también las de los archivos de adentro de una carpeta
  eliminada), y sale de los favoritos y de los archivos recientes.
- **Convertir a TXT** escribe un `.txt` al lado del archivo, tal como se lee el documento en la vista GitHub.
- **Abrir en una instancia dedicada** (clic derecho en una carpeta) abre la carpeta en un Vigía propio, con su
  ventana, su configuración y sus pestañas; *Acceso directo en el escritorio (instancia dedicada)* le pone un lanzador en
  el escritorio. Desde una terminal: `vigia --profile "Nombre" carpeta`.

## Índice, búsqueda en las carpetas y buscar en el documento

- **Índice** (`Ctrl+Mayús+O`, el panel CONTENIDO): los títulos del documento; un clic va a uno.
- **Buscar en las carpetas** (`Ctrl+Mayús+F`): todos los archivos Markdown de las carpetas abiertas, resultados por
  archivo y línea; un clic abre el archivo en esa coincidencia.
- **Buscar y reemplazar** en el documento (`Ctrl+F`, `Ctrl+H`, `F3` y `Mayús+F3`), con *Coincidir mayúsculas*.
- **Disposición** (*Ver → Disposición*, o el último botón de la barra): los paneles de archivos y de contenido a
  cualquier lado del texto, uno arriba del otro o lado a lado. *Ver → Ancho del texto* ensancha la columna hasta toda
  la ventana.

<p align="center"><img src="docs/images/layout_es.png" width="420" alt="Las disposiciones de los paneles"></p>

## Guardado, recarga en vivo y recuperación

- **Autoguardado**, activado por defecto: un archivo con nombre se guarda solo un momento después de que dejas de
  escribir (el botón *Autoguardado* de la barra, o *Archivo → Autoguardado*). Nunca escribe encima de un cambio hecho
  por otro programa.
- **Recarga en vivo:** un cambio hecho en el disco por otro programa se ve al instante. Si tienes cambios sin guardar,
  Vigía pregunta antes: *Conservar mis cambios* o *Recargar*. Si el cambio aparece al guardar, `Esc` en esa pregunta
  cancela el guardado: no se escribe encima del archivo ni se recarga nada.
- **Recuperación:** cada 20 segundos, y al terminar la sesión, un documento con cambios sin guardar deja un borrador en
  `~/.local/state/vigia/recovery`. Si Vigía se cierra sin guardar, el próximo arranque ofrece recuperar cada borrador. Si
  solo se detiene la página del editor (por falta de memoria, por ejemplo), vuelve a iniciarse sola con ese borrador, o
  con el archivo.
- **Exportar a HTML** escribe una sola página con el aspecto de GitHub, los diagramas dibujados y las imágenes del
  documento adentro, así se ve igual en cualquier lado. **Imprimir / PDF** imprime la vista GitHub (el diálogo de
  impresión puede guardar un PDF).

## Ortografía, temas e idioma

- **Ortografía** (*Edición → Corrector ortográfico*, activada por defecto, con inglés, español y japonés elegidos)
  subraya las palabras que ningún idioma elegido conoce; con clic derecho en una hay sugerencias, *Omitir* (hasta
  cerrar Vigía) y *Agregar al diccionario*. *Edición → Idiomas y diccionario del corrector…* elige los idiomas
  que se revisan a la vez, entre los diccionarios Hunspell del sistema (`hunspell-en-us`, `hunspell-es`…), agrega
  otro diccionario Hunspell y muestra las palabras que agregaste. El japonés nunca se marca.
- **Tema** (*Ver → Tema…*): claro, oscuro o automático (sigue al escritorio), y doce colores para el ícono y el
  resaltado; celeste por defecto.
- **Idioma:** *Ver → Idioma*, inglés, español o japonés, al instante.
- **Zoom:** la barra de abajo a la derecha, `Ctrl` + rueda del mouse, `Ctrl++`, `Ctrl+-` y `Ctrl+0`.

<p align="center"><img src="docs/images/theme_es.png" width="320" alt="La ventana del tema"> <img src="docs/images/spell_es.png" width="320" alt="La ventana de ortografía"></p>

## Enlaces

Los enlaces de un documento abren solo páginas web, correo, otros archivos Markdown (en una pestaña), imágenes y PDF
(en su visor). Un enlace a cualquier otro archivo —un programa, un script— lo muestra en el gestor de archivos en vez
de ejecutarlo.

## Actualizaciones

*Ayuda → Buscar actualizaciones…*, y una vez al día por sí solo (se puede apagar en *Ayuda → Acerca de Vigía*). Cuando
hay una versión nueva, Vigía ofrece *Actualizar ahora*, *Ver novedades* o *Más tarde*. El paquete se descarga con su
firma, hecha con una de las claves de publicación y válida solo para Vigía, para la versión ofrecida y para ese mismo
paquete; un paquete sin una firma válida se borra y nunca se instala, y de una versión publicada que no trae esa firma
solo se ofrece la página. Cada documento con cambios se guarda o se pregunta. Después `pkexec` pide la contraseña de
administrador y ejecuta `/usr/libexec/vigia/install-update`, que copia el paquete a una carpeta nueva que solo root puede
escribir, vuelve a comprobar la firma en esa copia y que sea la versión ofrecida, e instala la copia con `apt-get`: un
paquete cambiado en el medio, u otra versión, se rechaza. El Vigía nuevo abre con las mismas pestañas.

<p align="center"><img src="docs/images/about_es.png" width="360" alt="La ventana Acerca de"></p>

## Menús y atajos

Cada entrada de la barra de menús, con el atajo que muestra el programa; › abre un submenú.

### Archivo

| Entrada | Atajo |
|---|---|
| Nueva pestaña | `Ctrl+N` |
| Abrir… | `Ctrl+O` |
| Abrir reciente › el ejemplo, los últimos archivos abiertos, *Borrar lista* | |
| Abrir carpeta… | |
| Cerrar todas las carpetas | |
| Carpetas al iniciar › *Reabrir las carpetas de la última sesión* · *Empezar limpio, sin carpetas* · *Empezar limpio, solo con las carpetas fijadas* | |
| Guardar | `Ctrl+S` |
| Guardar como… | `Ctrl+Mayús+S` |
| Autoguardado | |
| Reabrir las pestañas al iniciar | |
| Pestaña de vista previa para los archivos del panel (la pestaña de paso; apagada, cada clic abre una pestaña propia) | |
| Exportar a HTML… | |
| Imprimir / PDF… | `Ctrl+P` |
| Mostrar en la carpeta (el gestor de archivos, con el archivo seleccionado) | |
| Cerrar pestaña | `Ctrl+W` |
| Reabrir la pestaña cerrada | `Ctrl+Mayús+T` |
| Salir | `Ctrl+Q` |

### Edición

| Entrada | Atajo |
|---|---|
| Deshacer · Rehacer | |
| Buscar… | `Ctrl+F` |
| Reemplazar… | `Ctrl+H` |
| Buscar siguiente (anterior: `Mayús+F3`) | `F3` |
| Solo lectura | `Ctrl+Mayús+L` |
| Corrector ortográfico | |
| Idiomas y diccionario del corrector… | |

### Formato

| Entrada | Atajo |
|---|---|
| Negrita · Cursiva · Tachado · Código en línea | |
| Título › H1 … H6 · Párrafo | |
| Cita · Lista con viñetas · Lista numerada · Lista de tareas · Bloque de código · Línea horizontal · Aumentar sangría · Reducir sangría | |
| Insertar tabla · Insertar enlace · Insertar imagen | |

### Ver

| Entrada | Atajo |
|---|---|
| Editor visual | `Ctrl+1` |
| Código Markdown | `Ctrl+2` |
| Vista GitHub | `Ctrl+3` |
| Panel de archivos | `Ctrl+Mayús+E` |
| Índice | `Ctrl+Mayús+O` |
| Buscar en las carpetas | `Ctrl+Mayús+F` |
| Archivos recientes en el panel | |
| Disposición › seis disposiciones · *Elegir la disposición con dibujos…* | |
| Ancho del texto › *Normal (como GitHub)* · *Ancho* · *Muy ancho* · *Toda la ventana* | |
| Tema… | |
| Acercar | `Ctrl++` (o `Ctrl+=`) |
| Alejar | `Ctrl+-` |
| Restablecer zoom | `Ctrl+0` |
| Idioma › English · Español · 日本語 | |

### Ayuda

| Entrada | Atajo |
|---|---|
| Manual de usuario (esta guía, en PDF) | `F1` |
| Guía de Markdown (GitHub), en el navegador, en el idioma de los menús | |
| Documento de ejemplo — recorrido por las tres vistas | |
| Mostrar el ejemplo en Abrir reciente | |
| Buscar actualizaciones… | |
| Acerca de Vigía | |

### Otras teclas y menús del clic derecho

- **Pestañas:** `Ctrl+Tab` o `Ctrl+AvPág` la siguiente, `Ctrl+Mayús+Tab` o `Ctrl+RePág` la anterior. Clic derecho en
  una pestaña: *Cerrar pestaña*, *Cerrar las otras pestañas*, *Cerrar las pestañas de la derecha*, *Cerrar todas las
  pestañas*, *Reabrir la pestaña cerrada*.
- **Panel de archivos:** `F2` cambia el nombre y `Supr` elimina el elemento seleccionado (con el árbol desbloqueado).
  Clic derecho en un archivo o carpeta: *Abrir*, *Copiar ruta*, *Mostrar en la carpeta*, *Agregar a favoritos*;
  *Nuevo archivo Markdown* y *Nueva carpeta* (en una carpeta), *Cambiar nombre*, *Eliminar*, *Convertir a TXT* (en un
  archivo); *Abrir en una instancia dedicada* y *Acceso directo en el escritorio (instancia dedicada)* (en una
  carpeta); y en una carpeta abierta *Fijar arriba*, *Subir*, *Bajar*, *Cerrar esta carpeta*. Clic derecho en un
  favorito: *Quitar de favoritos*, *Subir*, *Bajar*, *Ordenar A → Z*, *Quitar los que ya no existen*, *Vaciar la
  lista…*.
- **La cabecera del panel:** el candado, *Actualizar*, el orden (las flechas) y *Agregar carpeta…*.
- **La barra de estado:** las palabras del documento y el zoom: −, el deslizador, + y el porcentaje (un clic vuelve a
  100 %).
- **Al eliminar:** la pregunta tiene *No volver a preguntar en esta ventana*.

## Todavía no en la versión para Linux

La versión para Windows 3.6.x tiene esto, y esta todavía no:

- un color propio para cada carpeta del panel de archivos;
- un botón que pliega todas las carpetas, o las abre todas;
- mover archivos y carpetas arrastrándolos en el árbol, y deshacer y rehacer los cambios de nombre y los movimientos;
- arrastrar un panel por su título a un borde de la ventana (aquí: *Ver → Disposición*), y reordenar los favoritos
  arrastrándolos (aquí: clic derecho → *Subir* / *Bajar*);
- *Archivo → Nueva ventana* (una segunda ventana de la misma instancia);
- la posición de la ventana, y un ancho propio para cada disposición de los paneles, guardados para el próximo arranque;
- las carpetas de herramientas (`node_modules`, `bin`, `obj`…) fuera del árbol y de la búsqueda, y *Coincidir
  mayúsculas* y un resultado por coincidencia en la búsqueda (aquí: uno por línea, 500 como máximo);
- *Abrir con Vigía* en una carpeta, en el gestor de archivos;
- diccionarios de ortografía propios, entre ellos el español del Uruguay (aquí: los diccionarios Hunspell del
  sistema);
- el color del tema en el ícono del programa fuera de sus propias ventanas.

## Solución de problemas

| Qué pasa | Qué hacer |
|---|---|
| Los botones de formato están grises | Funcionan en las vistas Visual y Markdown con *Editar* elegido (`Ctrl+1`, `Ctrl+Mayús+L`). |
| *Nuevo archivo Markdown*, *Nueva carpeta*, *Cambiar nombre* o *Eliminar* no hacen nada | Desbloquea el árbol: el candado de arriba del panel de archivos. |
| No se subraya ninguna palabra | Instala un diccionario (`sudo apt install hunspell-en-us hunspell-es`) y elígelo en *Idiomas y diccionario del corrector*. |
| Vigía se cerró de golpe | Ábrelo otra vez: ofrece recuperar cada documento sin guardar. |
| Una imagen no se ve | Se ve cuando su ruta es correcta; un `![[nombre]]` se busca en la carpeta del documento y en las carpetas abiertas. |
| La ventana queda en blanco con un controlador de video viejo | Ábrelo con `WEBKIT_DISABLE_DMABUF_RENDERER=1 vigia`. |

La configuración se guarda en `~/.config/vigia/settings.ini`, con el guardado anterior en `settings.ini.bak`, que se lee
si el archivo está dañado; borrar `settings.ini` con Vigía cerrado la reinicia.

<!-- end of the user guide -->

## Notas técnicas

El editor es una página web (`web/`: TOAST UI Editor, marked, Mermaid, KaTeX, highlight.js, DOMPurify), la misma página
que en la versión para Windows, mostrada por WebKitGTK; el programa alrededor es C con GTK 4. La página es tan segura
como en Windows: viene de `vigia-app://app/` (solo se sirve la carpeta del programa) con una política de seguridad de
contenido que ejecuta solo los scripts del programa, así que un `<script>` escrito en un documento nunca se ejecuta y
el HTML de un documento se limpia antes de mostrarse; las imágenes del documento vienen de `vigia-doc://doc/<ruta>`,
servidas solo si el documento alcanza el archivo (su carpeta, y las carpetas del panel en las que está) o si es una
imagen; la página nunca navega, no abre ventanas, no recibe permisos (cámara, ubicación, notificaciones), no tiene
herramientas de desarrollo, WebAudio ni WebGL, y usa una sesión de red efímera, así que WebKit no guarda nada en el
disco. La ortografía usa Enchant. Los archivos se escriben mediante un archivo temporal renombrado sobre el viejo,
conservando los permisos; un archivo que es un enlace se escribe donde apunta.

## Compilar

```sh
sudo apt install build-essential pkg-config libgtk-4-dev libwebkitgtk-6.0-dev libjson-glib-dev libsoup-3.0-dev \
                 libgnutls28-dev libenchant-2-dev python3 librsvg2-bin xvfb xdotool weston
make                # build/bin/vigia; corre desde ahí, con web/ y samples/ del árbol
make check          # la autoprueba (en una pantalla virtual) y la auditoría del código
make deb            # out/vigia_<versión>_amd64.deb
sudo make install   # o esto, en /usr/local (PREFIX=... para cambiarlo)
```

La versión se escribe solo en `src/version.h`; el programa, el paquete, la página de manual y las guías la leen de ahí.
`make shots` toma las capturas en una pantalla virtual y `make guides` escribe las guías de usuario (`python3-docx`,
LibreOffice y `poppler-utils`). `xdotool` y `weston` solo hacen falta para `tools/check_window.sh`.

Probado con: Linux Mint 22.3 (kernel 6.8), GCC 13.3, GTK 4.14.5, WebKitGTK 2.52.6, Enchant 2.3.3, en el escritorio
Cinnamon 6.6 (X11), y en pantallas virtuales: X11 (Xvfb) y Wayland (Weston 13, sin pantalla y anidado). Otros
escritorios, como GNOME y KDE Plasma, se van a probar más adelante.

### Firmas de las versiones publicadas

Una versión publicada lleva el paquete y dos firmas, así cada copia instalada encuentra la que comprueba. Las dos son el
texto en base64 de una firma ECDSA P-256 / SHA-256 (r y s, 64 bytes) hecha con una de las dos claves de publicación,
cuyas partes públicas están en `src/signature.c`:

| Archivo | Qué se firma | Quién la comprueba |
|---|---|---|
| `vigia_<versión>_<arq>.deb.sigv2` | la línea `vigia-linux <versión> <sha256>` en UTF-8, con un espacio entre sus partes y sin salto de línea al final: la etiqueta de la versión publicada sin la `v`, y el SHA-256 del paquete en hexadecimal minúscula | las versiones posteriores a la 3.6.5 |
| `vigia_<versión>_<arq>.deb.sig` | los bytes del paquete | la 3.6.5 y las anteriores |

Vigía arma esa línea por su cuenta, con la versión que ofreció y el paquete que descargó, e `install-update` la vuelve a
armar con su propia copia.

## Comprobaciones

| Comando | Qué prueba |
|---|---|
| `make check` | `vigia --selftest` en una pantalla virtual y después `tools/audit_sources.py`. |
| `vigia --selftest=<log>` | Archivos descartables: cada texto de la interfaz en los tres idiomas con los mismos marcadores; las direcciones de la página y qué alcanza un documento (enlaces fuera de la carpeta incluidos); lectura y escritura con BOM, CRLF, enlaces y permisos; los enlaces `[[nombre]]`; las imágenes de una página exportada; versiones, versiones publicadas y su firma (válida solo para este programa, esa versión y esos bytes); cómo se instala una actualización (desde una copia que solo root puede escribir, con reemplazos de `apt-get` y `dpkg-deb`: un paquete cambiado después de la comprobación, o un enlace en su lugar, se rechaza). Después la página real del editor: un documento con un script, un manejador de eventos y una imagen se muestra en la vista GitHub (nada de eso corre, eval se rechaza, un archivo fuera de alcance no se sirve), se guarda byte a byte, otro programa lo reemplaza en el disco y se recarga, se exporta a HTML y se convierte a texto; al guardar sobre un archivo que cambió otro programa se pregunta, y ahí `Esc` no escribe ni recarga. Por último, se eliminan un archivo y una carpeta en el panel Archivos: sus pestañas se cierran (también una cuya página todavía no había abierto), salen de los favoritos y de los recientes, y ningún guardado ni autoguardado los vuelve a crear. Código de salida = fallas. |
| `tools/check_window.sh x11`, `tools/check_window.sh wayland` | La ventana real en una pantalla privada (Xvfb; Weston para Wayland): una palabra escrita con el teclado se autoguarda, y un archivo reemplazado por otro programa no se pisa. |
| `tools/audit_sources.py` | Encabezados de licencia, comentarios en inglés, fines de línea, la versión solo en `src/version.h`, cada texto en los tres idiomas, sin código muerto (calibrado antes). |

---

## Licencia

Software libre bajo la **Licencia Pública General de GNU, versión 2 solamente** (GPL-2.0-only), sin garantía — ver
[`LICENSE`](LICENSE). © 2026 Gabriel Castiglia. Ícono: un catalejo dibujado para Vigía (2026), bajo la GPL-2.0 como el
resto.

| Componente | Licencia |
|---|---|
| TOAST UI Editor, ProseMirror, marked (+ extensiones alert, footnote, KaTeX), github-markdown-css, Mermaid, KaTeX, gemoji | MIT |
| highlight.js, jsdiff | BSD-3-Clause |
| DOMPurify | MPL-2.0 (bajo la opción MPL-2.0 de su licencia doble MPL-2.0 / Apache-2.0) |
| [GTK 4](https://gtk.org), [WebKitGTK](https://webkitgtk.org), [Enchant](https://abiword.github.io/enchant/), [libsoup](https://libsoup.org), [JSON-GLib](https://gitlab.gnome.org/GNOME/json-glib), [GnuTLS](https://gnutls.org) | LGPL |
| Diccionarios de ortografía, de tu distribución | sus propias licencias |

Todos los textos de licencia de los paquetes de la página del editor están en
[`web/THIRD-PARTY-LICENSES.txt`](web/THIRD-PARTY-LICENSES.txt) (instalado en `/usr/share/doc/vigia`, o en
`/usr/local/share/doc/vigia` después de `sudo make install`). Historial de versiones:
[`CHANGELOG.es.md`](CHANGELOG.es.md).
