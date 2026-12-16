# Historial de cambios

[English](CHANGELOG.md) · Español · [日本語](CHANGELOG.ja.md)

## 3.6.7 — 2026-12-16

- **`Ctrl+S` pregunta mientras se lee el cambio de otro programa.** Guardar en el cuarto de segundo después de que el
  archivo cambió en el disco escribía encima sin preguntar; ahora hace la misma pregunta que en cualquier otro momento, y
  su respuesta vale para ese cambio.
- **Una carpeta de red que deja de responder ya no congela la ventana.** Si los favoritos, los archivos recientes y las
  carpetas abiertas siguen ahí se pregunta en segundo plano, cada pocos segundos, y el panel sigue las respuestas; las
  filas de una carpeta abierta salen de su listado.
- **«license» en todo el inglés**, como en inglés de EE. UU.: *View license* en el menú, la página de manual y el
  paquete.
- Las actualizaciones ofrecen siempre el paquete amd64, el único que se publica.

## 3.6.6 — 2026-12-16

- **La firma de una actualización vale para un solo programa y una sola versión.** Ahora cubre el nombre de Vigía, la
  versión ofrecida y el SHA-256 del paquete (`vigia_<versión>_<arq>.deb.sigv2`), así que el paquete de otro programa o de
  otra versión, aunque también esté firmado, no pasa por este. Vigía la comprueba en el paquete descargado e
  `install-update` en su propia copia. Sin esa firma no se instala nada y solo se ofrece la página de la versión. Las
  versiones publicadas siguen llevando el `.sig` de antes, que comprueban las copias instaladas hasta la 3.6.5.
- **`Esc` cancela el guardado sobre un archivo que cambió otro programa.** En la pregunta de `Ctrl+S`, `Esc` (y cerrar la
  pregunta) no escribe encima del archivo ni lo recarga, y el próximo guardado vuelve a preguntar; hacía lo mismo que
  *Conservar mis cambios*.
- **`Esc` ya no pierde cambios.** En *¿Guardar los cambios?* al cerrar una pestaña, `Esc` cancela en vez de cerrar sin
  guardar, y en la oferta de recuperar un borrador lo conserva para el próximo inicio.

## 3.6.5 — 2026-12-16

- **Tu texto está a salvo en más casos.** Si el proceso de la página del editor se detiene (por falta de memoria, por
  ejemplo), la página vuelve a iniciarse con el último borrador o con el archivo; volvía vacía, y el guardado siguiente
  escribía eso encima del archivo. Un archivo abierto en la vista Markdown y editado en la Visual cambia solo donde lo
  editas, y cambiar de vista no lo marca como modificado ni se puede deshacer hasta dejar el documento vacío. Al terminar
  la sesión, lo escrito queda en los borradores.
- **Eliminar del todo ya no sigue los enlaces a carpetas**: vaciaba la carpeta a la que apuntaba un enlace.
- **Un archivo que no está en UTF-8** se abre en solo lectura, con un aviso, y nunca se sobrescribe; *Guardar como* crea
  una copia en UTF-8. Un archivo de solo lectura tampoco se sobrescribe.
- **Reabrir las pestañas al iniciar** podía cerrar Vigía al arrancar, y varios archivos abiertos a la vez
  (`vigia a.md b.md`) podían dejar abierto solo el último: cada archivo tiene su pestaña.
- Guardar a mano pregunta antes si otro programa cambió el archivo y el aviso no llegó, y el autoguardado lo dice cuando no
  puede guardar. Cerrar una pestaña que no se puede guardar pregunta qué hacer; la ventana no se cerraba y no decía nada.
- Recuperar el borrador de un archivo que ya está abierto usa su pestaña. *Guardar como* sobre un archivo abierto en otra
  pestaña se rechaza.
- Al guardar, un archivo sin salto de línea al final queda así, y uno que mezcla finales de línea conserva los suyos.
- **Panel de archivos**: cambiar un nombre, fijar u ordenar mantiene desplegadas las carpetas; *Nuevo archivo Markdown* y
  *Nueva carpeta* del clic derecho trabajan en esa carpeta; las carpetas abiertas no se renombran ni se eliminan desde el
  árbol; un archivo reciente tiene su propio menú (abría el de los favoritos); *Vaciar la lista…* pregunta antes; `F2`
  avisa si el árbol está bloqueado.
- Un `settings.ini` dañado ya no pierde la configuración: se lee el guardado anterior. El ancho del panel izquierdo se
  conserva.
- Instancias dedicadas: las carpetas con nombres en otros alfabetos, o con el mismo nombre, tienen una cada una, y el
  lanzador funciona con cualquier ruta.
- *Cerrar las otras pestañas* y *Cerrar todas las pestañas* preguntan de a una, y *Cancelar* corta ahí.
- Actualizaciones: si se cierra la ventana de la contraseña, lo dice, y las pestañas que se cerraron para actualizar se
  vuelven a abrir.
- `Esc` cierra todos los cuadros; los botones del zoom tienen nombre para los lectores de pantalla; cada menú tiene una
  tecla de acceso distinta para cada entrada; *Abrir reciente* muestra los guiones bajos y el nombre nuevo de un archivo
  renombrado; el tema sigue al escritorio también sin el portal de configuración; el apóstrofo tipográfico (*don’t*) está
  bien para el corrector.
- El índice lista los títulos de la vista que se ve, así un clic siempre va al correcto.
- El documento de ejemplo es el recorrido por las tres vistas. `--shot` termina con 1 si la página no cargó o salió vacía.

## 3.6.4 — 2026-12-14

- **Ícono nuevo: un catalejo**, dibujado plano como el faro de antes, en crema con contorno negro sobre el
  color del tema; la lente lleva un tono más claro de ese color. El faro pasa a ser el ícono de Faro, otro programa
  del mismo autor.

## 3.6.3 — 2026-12-13

- **Eliminar un archivo o una carpeta en el panel Archivos cierra sus pestañas sin guardar**: la del archivo, las de
  los archivos de adentro de la carpeta y una pestaña cuya página todavía no había abierto. También lo saca de
  *Favoritos* y de *Abrir reciente*. Una pestaña que quedaba abierta volvía a crear el archivo eliminado con `Ctrl+S`
  o con el autoguardado. La versión para Windows ya lo hacía.
- **Una actualización se instala desde una copia que solo root puede escribir.** El paquete descargado quedaba en la
  carpeta del usuario entre la comprobación de su firma y `pkexec apt-get install`, así que otro programa del mismo
  usuario podía cambiarlo mientras se pedía la contraseña de administrador. Ahora pkexec ejecuta
  `/usr/libexec/vigia/install-update`, que copia el paquete a una carpeta nueva de root en `/var/cache`, comprueba la
  firma de la versión en esa copia (y que sea el paquete de Vigía de la versión ofrecida) y hace que apt-get instale la
  copia; un paquete cambiado en el medio, u otra versión firmada como una más vieja, se rechaza y no se instala nada.
- Cerrar una pestaña mientras su página todavía mandaba un mensaje podía hacer que Vigía se cerrara de golpe.

## 3.6.2 — 2026-11-30

- **Documentación revisada.** El README y las guías suman *Menús y atajos* y *Todavía no en la versión para Linux*.
- *Ayuda → Manual de usuario* encuentra la guía también después de `sudo make install` (en
  `/usr/local/share/doc/vigia`).
- *Idiomas y diccionario del corrector…* muestra primero los idiomas elegidos y después los demás, en orden
  alfabético; aparecían sin ningún orden.
- En inglés, la ventana Acerca de dice *View licence* (ortografía británica, como el resto).

## 3.6.1 — 2026-11-30

- **Una página HTML exportada con fórmulas ya no necesita la red:** la hoja de estilos de KaTeX va dentro de la
  página con sus fuentes, como ya iban las imágenes. Se cargaba desde una CDN, así que sin conexión las fórmulas se
  veían sin formato.

## 3.6.0 — 2026-11-30

La primera versión para Linux, basada en la versión para Windows 3.6.0. Todavía no tiene: un color para cada
carpeta, el botón que pliega todas las carpetas, mover archivos arrastrándolos en el árbol con deshacer, arrastrar
paneles y favoritos, *Archivo → Nueva ventana* en una instancia dedicada, *Abrir con Vigía* en las carpetas,
diccionarios propios y el color del tema en el ícono fuera de las ventanas del programa.

- **La misma página del editor que en Windows** (TOAST UI Editor, marked, Mermaid, KaTeX), mostrada por WebKitGTK, en
  una ventana GTK 4 escrita en C; en Wayland y X11. En una ventana angosta, los botones de la barra que no entran
  pasan a un menú ⋯, como en Windows.
- Vistas Visual, Markdown y GitHub, pestañas, panel de archivos con favoritos, archivos recientes, carpetas fijadas,
  orden y elección al iniciar, Índice, búsqueda en las carpetas, buscar y reemplazar, disposición de los paneles,
  ancho del texto, zoom.
- Recarga en vivo con GFileMonitor (también para los programas que guardan renombrando un archivo nuevo sobre el viejo),
  autoguardado que nunca pisa el cambio de otro programa, borradores de recuperación; al guardar se conservan el
  formato, los fines de línea y el BOM.
- Ortografía con Enchant y los diccionarios Hunspell del sistema, varios idiomas a la vez.
- Exportación a HTML autónomo, impresión, Convertir a TXT, enlaces `[[nombre]]` e imágenes `![[imagen]]`.
- La página tan segura como en Windows: solo corren los scripts del programa, sin navegación, sin permisos, WebKit no
  guarda nada en el disco, y un documento alcanza solo su carpeta y las carpetas del panel en las que está.
- Eliminar manda a la Papelera del escritorio; instancias dedicadas (`--profile`) con un lanzador en el escritorio.
- Actualizaciones que se instalan solas: un paquete Debian firmado con las claves de publicación, instalado con
  `pkexec apt-get`.
- Inglés, español y japonés; tema claro, oscuro o automático y doce colores.
- Paquete Debian, página de manual, guías de usuario (Word y PDF) en tres idiomas y `make check` con una autoprueba de
  la página real del editor.
