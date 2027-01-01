# FF8 Reborn

**[Descargar para Windows](https://github.com/Faga250885/FF8-Reborn/releases/latest/download/FF8-Reborn-Setup.exe)** · **[Descargar para Steam Deck](https://github.com/Faga250885/FF8-Reborn/releases/download/v1.9.2-deck.1/FF8-Reborn-Deck-Setup)** · [Read in English](README.md) · [Galería de capturas](docs/GALERIA.md)

> [!IMPORTANT]
> **Versión 1.5: el motor del juego corre a 60 FPS.** FF8 Reborn ya no genera cuadros intermedios. Ahora hace que el propio motor de FINAL FANTASY VIII avance y dibuje 60 veces por segundo en ciudades, en el mapamundi y en las batallas. En busca de estabilidad, esta versión ofrece **Original**, **30 FPS** o **60 FPS**; pronto trabajaremos en una versión de 120 FPS. [Cómo funciona y por qué es mejor](#el-motor-a-60-fps)

> [!NOTE]
> **Steam Deck.** La versión 1.9.2-deck.1 lleva el mismo motor a 60 FPS. Está compilada y probada con el renderizador de Deck en un PC con Windows; versiones 1.7 anteriores ya se han jugado en una Deck física. Ahí también se empieza en 60 FPS, y la velocidad que eliges nunca cambia sola. En una escena que la consola no sostenga a 60, el juego va algo más lento; elige 30 FPS si lo notas. Usa **Pantalla → Buscar actualizaciones** y reinicia el juego para instalar la [actualización de Deck](https://github.com/Faga250885/FF8-Reborn/releases/tag/v1.9.2-deck.1).

FF8 Reborn es un mod visual gratuito para **FINAL FANTASY VIII Remastered** de Steam. Hace que el motor del juego corra a 60 FPS en Windows y Steam Deck, sin generar cuadros, o te deja la cadencia original. También puedes ampliar la cámara de batallas y mapamundi y ajustar cómo se integran los modelos con los fondos prerenderizados. Todo se cambia desde el menú mientras juegas.

**Compatibilidad con los seis idiomas del juego en Steam.** El menú de Reborn y sus avisos en pantalla siguen automáticamente el idioma del lanzador. [Inglés, español, francés, alemán, italiano y japonés](docs/GALERIA.md#menu-languages)

Si F8 no abre al jugar en japonés con una versión anterior, ejecuta el instalador actual para actualizar.

**En desarrollo.** Si encuentras un fallo, abre **Pantalla → Reportar un error** en el menú del mod. Describe dónde ocurrió y, si quieres, adjunta el registro de la sesión. También puedes [abrir una incidencia en GitHub](https://github.com/Faga250885/FF8-Reborn/issues/new?template=bug.yml).

## Video del mod en acción

El juego original, luego el mod y luego los dos lado a lado: el motor a 60 FPS, las texturas HD, la pantalla ancha, el menú en vivo y los fondos HD.

[![FF8 Reborn 1.7.1: el juego original junto al mod en el mapamundi](docs/images/video-1.7.1.jpg)](https://youtu.be/-xoelaHA7Yk)

[Ver en YouTube](https://youtu.be/-xoelaHA7Yk) · [Descargar el video (MP4, 1080p a 60 FPS, 3:12, en inglés)](https://github.com/Faga250885/FF8-Reborn/releases/download/v1.7.1/FF8-Reborn-video.mp4)

## El menú durante la partida

Abre el menú con **F8** o **Select + Start** y cambia los ajustes mientras juegas. La sección activa permanece resaltada y la manito recorre las opciones y las secciones superiores. Haz clic en cualquier imagen para abrirla a tamaño completo.

[![El menú de Reborn recorre los seis idiomas del juego](docs/images/menu-languages.gif)](docs/GALERIA.md#menu-languages)

[Abrir las capturas individuales del juego a tamaño completo](docs/GALERIA.md#menu-languages)

**Display**

[![Opciones de pantalla en el nuevo menú clásico](docs/images/settings-display.png)](docs/images/settings-display.png)

**Screen filter**

[![Opciones de filtro en el nuevo menú clásico](docs/images/settings-filter.png)](docs/images/settings-filter.png)

**Menu settings**

[![Tamaño del menú y atajos del mando](docs/images/settings-menu-size.png)](docs/images/settings-menu-size.png)

Estas vistas utilizan el renderizador actual del mod sobre una escena capturada del juego. También puedes ver el [instalador](#instalar-y-jugar), el [aviso y las pantallas de actualización](docs/GALERIA.md#settings-menu).

## El motor a 60 FPS

**Qué hacía el mod hasta la versión 1.4.** El juego avanzaba a su ritmo original: 30 pasos por segundo en ciudades y mapamundi y 15 en batalla. El mod grababa las órdenes de dibujo de cada cuadro y las volvía a dibujar entre dos cuadros del juego con los vértices en posiciones intermedias. Era generación de cuadros por interpolación de geometría: las imágenes intermedias no las producía el juego. Para lograrlo había que emparejar los vértices de un cuadro con los del siguiente, comparar el resultado con la imagen del juego y mostrar el cuadro original cuando algo no cuadraba. Además, había que esperar al cuadro siguiente antes de poder interpolar, lo que añadía un paso de retraso.

**Qué hace desde la versión 1.5.** El motor de la edición Remastered es el ejecutable de PC de 2013 traducido a funciones nativas dentro de `FFVIII_EFIGS.dll`. El mod intercepta los bucles de ese motor y los hace avanzar a 60 pasos por segundo. En ciudades, mapamundi y batallas, los escenarios y modelos 3D de cada cuadro los dibuja el juego. Las dos excepciones, los efectos de magia y Triple Triad, se explican abajo.

| Escena | Hasta la 1.4 | Desde la 1.5 |
| --- | --- | --- |
| Ciudades | 30 pasos por segundo y cuadros interpolados por el mod. | El bucle del juego corre a 60 pasos por segundo con un temporizador de alta resolución (el limitador original espera en milisegundos enteros y no puede sostener 16,7 ms). Los guiones de la escena conservan su cadencia de 30 por segundo. En cada paso, el desplazamiento y el avance de la animación valen la mitad, y el motor construye la pose mezclando los dos fotogramas clave vecinos. |
| Mapamundi | 30 pasos por segundo y cuadros interpolados por el mod. | El bucle corre a 60. La posición, el rumbo y la cámara avanzan la mitad en cada paso y el resto se arrastra al siguiente. Los objetos errantes, las texturas animadas y el contador de pasos, del que dependen los encuentros, se ejecutan un paso sí y otro no: la velocidad del juego y la frecuencia de combates no cambian. |
| Batallas | 15 pasos por segundo y cuadros interpolados por el mod. | La lógica sigue a 15 pasos por segundo, así que las barras de turno, el daño, las ventanas de entrada y la duración de las animaciones son las originales. Entre dos pasos, el motor vuelve a dibujar tres veces el escenario y todos los modelos (grupo, enemigos, G.F. y modelos adicionales) con la cámara, la matriz de cada actor y sus huesos en valores intermedios. Los cambios de plano se detectan y no se mezclan. |
| Entrada a batalla | Remolino y barrido a 30. | El remolino y el barrido avanzan a 60 con medios pasos, y la pantalla de carga se presenta a 60 en lugar de a 15. |
| Triple Triad | 15 pasos por segundo y cuadros interpolados por el mod. | El minijuego ya dibuja 60 cuadros por segundo por su cuenta, así que el mod los muestra tal cual. |
| Menús del juego | Entre 50 y 60 FPS, igualados a 60 por el mod. | El juego los dibuja a su ritmo propio: entre 55 y 60 FPS con el menú abierto, y algo menos durante el segundo en que se abre o se cierra. |
| Vídeos | Cadencia original. | Cadencia original. |

**Un matiz en los efectos de magia.** Las llamas, chispas y demás efectos de batalla son polígonos 2D que el motor crea una vez por paso de lógica, es decir, 15 veces por segundo. Para que no desentonen junto a modelos que se mueven a 60, el mod los localiza en la lista de dibujo del motor, empareja cada pieza con la del paso anterior y la coloca en posiciones intermedias. Las piezas que comparten un borde forman una superficie, como una ola, una placa de hielo o un abanico de luz, y cada esquina de esa superficie tiene que ir a un solo sitio o se abriría una grieta en la unión. La pieza que no tiene pareja, o cuya pareja no coincide con la de sus vecinas, viaja con ellas; la superficie en la que coinciden muy pocas conserva entera el paso del motor. Junto con Triple Triad, es la única parte de la imagen cuya posición calcula el mod. El HUD y los menús de batalla se dibujan tal cual en cada cuadro, en pantalla ancha y en 4:3.

**Por qué es mejor que la generación de cuadros.**

- Cada cuadro 3D lo dibuja el motor a partir de su propio estado. Desaparecen los fallos típicos de emparejar dos cuadros: triángulos estirados, parpadeos del HUD y cuadros retenidos cuando la comprobación fallaba.
- En ciudades y mapamundi cada cuadro es un paso real del juego: no hay que esperar al cuadro siguiente y desaparece el paso de retraso que añadía la interpolación. En batalla, las poses intermedias se siguen calculando entre el paso de lógica anterior y el actual.
- No cuesta más. En un Ryzen 5 7600X con una RTX 5070 a 1280 × 720, la misma ruta de 87 segundos consumió prácticamente la misma CPU, GPU y energía que la versión 1.4.35 a 60 FPS (unos 30 W en ambos casos). Volver a dibujar una batalla entre dos pasos lleva entre 0,5 y 2,7 ms, y colocar los efectos de magia, 0,2 ms de media.
- La cadencia se mantiene. En esas pruebas se midieron 60 cuadros por segundo en ciudades y mapamundi, y entre 55 y 60 en cada segundo de batalla, también durante la carga del combate. La excepción es el momento más pesado de dos invocaciones, descrito en Límites conocidos.

**Por qué 60 y todavía no 120.** 60 es el doble exacto del ritmo de ciudades y mapamundi y el cuádruple del de batalla, y es la cadencia que hemos podido comprobar en todo el juego. La opción de 120 FPS de las versiones anteriores dependía de la generación de cuadros y se retira con ella. Una versión de 120 FPS con este mismo método queda aplazada por ahora.

**Si el equipo no llega a 60.** Con el motor a 60, un cuadro que tarda más de 16,7 ms retrasaría el juego. En batalla, un momento que no cabe, como un efecto de más de mil piezas que el motor dibuja de nuevo en cada cuadro, se muestra en la mitad de cuadros mientras dura: 30 por segundo, cada uno dibujado por el motor, con la batalla a su velocidad normal. Vuelve a 60 un cuarto de segundo después de que los cuadros quepan otra vez. Más allá de eso, se mantiene la velocidad que elegiste. En un equipo que no llega a 60, con una pantalla a 50 Hz o con un límite de 40 FPS en Steam Deck, las ciudades, el mapamundi y las batallas van más lentos; elige 30 FPS u Original en F8.

**Edición japonesa.** El motor a 60 funciona igual con `FFVIII_JP.dll` que con `FFVIII_EFIGS.dll` (inglés, español, francés, alemán e italiano). La interpolación de las versiones anteriores ya no forma parte del mod.

**Límites conocidos.** En el PC de pruebas, la tormenta de Quezacotl (de 2 a 4 segundos) y la llegada de Doomtrain (unos 6 segundos) dibujan más de mil piezas por cuadro y se muestran a 30 cuadros por segundo; después vuelven a 60. Algunos efectos de invocaciones y magias están hechos para la imagen 4:3. En pantalla ancha, la ola y los rayos de luz de Sirena o el campo de hielo de Shiva terminan donde terminaba la imagen 4:3, igual que en versiones anteriores. Triple Triad conserva su tablero 4:3 entre barras laterales.

## Novedades de la versión 1.9.2 (Windows) y 1.9.2-deck.1 (Steam Deck)

- **Los trenes llegan hasta el borde de la pantalla.** En panorámico, los trenes del mapamundi desaparecían antes de salir de la imagen, donde acabaría una pantalla 4:3. Ahora se ven enteros hasta el borde real. Los coches y otros vehículos del mapamundi reciben el mismo arreglo.
- **Personajes detallados en el mapamundi (experimental, apagado de fábrica).** Squall, con su ropa habitual o de uniforme, Zell y Selphie pueden usar los modelos que tienen en los pueblos. Se activa en **F8 → Pantalla → Personajes del mapa → Experimental** y cambia al instante. Los modelos salen de tu propia copia del juego.

## Novedades de la versión 1.9.1 (Windows) y 1.9.1-deck.1 (Steam Deck)

- **Los combates contra jefes ya no se quedan en negro.** A 30 o 60 FPS, los combates con modelos muy grandes podían mostrar solo los menús sobre una pantalla negra mientras la pelea seguía. Pasaba con el X-ATM092 en Dollet, y podía pasar también con el BGH251F2 y en el combate final.
- **Fondos HD corregidos en 82 lugares.** En Dollet, la Base Lunar, el puente del Jardín y otros sitios, parte del escenario se había hecho con el cielo de detrás y se veía borroso. Si tienes las texturas HD, elige **F8 → Pantalla → Texturas HD → Descargar actualización** (cerca de 1 GB, opcional).
- **El movimiento suave y la cámara con el stick derecho vienen activados.** Son **Animaciones fluidas** y **Cámara del mapamundi**. Si ya habías cambiado alguna, se respeta tu elección. No están disponibles en la edición japonesa.
- **Menú F8 más cómodo.** En las pestañas de arriba, izquierda y derecha cambian la sección al momento, y abajo entra directo a sus opciones.

## Novedades de la versión 1.9.0 (Windows) y 1.9.0-deck.1 (Steam Deck)

- **Cámara moderna en el mapamundi.** A pie, el stick derecho gira la cámara libremente y permite mirar desde arriba o hacia el cielo. L2 (LT) la acerca y R2 (RT) la aleja.
- **Tiene cuerpo.** La cámara no atraviesa el suelo ni las montañas: en una loma mira desde más arriba y ante una pared se acerca a Squall. Se mueve y vuelve con suavidad, sin temblores.

Viene desactivada: elige **F8 → Pantalla → Cámara del mapamundi → Stick derecho**. Mientras está activa, R2 hace zoom en lugar de cambiar entre la vista cercana y la lejana. Los vehículos deberían conservar su cámara original. No está disponible en la edición japonesa.

## Novedades de la versión 1.8.1 (Windows) y 1.8.1-deck.1 (Steam Deck)

- **Camina en cualquier dirección por el mapamundi.** A pie, Squall sigue el stick izquierdo en todos los ángulos, no solo en ocho direcciones. Va con **F8 → Pantalla → Animaciones fluidas**, que viene desactivada. El teclado y la cruceta funcionan como antes. No está disponible en la edición japonesa.
- **Adiós a los triángulos en el cielo del mapamundi.** Con la cámara cerca del suelo, trozos grandes de terreno podían tapar el cielo durante un cuadro. Era un fallo del juego original.
- **Batallas más estables.** Una comprobación que el mod hace cada segundo en las batallas ya no espera a la tarjeta gráfica, una pausa que podía causar pequeños tirones.

Gracias a [dafepro](https://github.com/dafepro), autor del cambio de las batallas y del movimiento analógico en las ciudades, que ahora llevamos también al mapamundi.

## Novedades de la versión 1.8.0 (Windows) y 1.8.0-deck.1 (Steam Deck)

- **Trucos (sección nueva en F8).** **Extraer hasta 100** guarda hasta 100 de una magia con una sola extracción que salga bien, y **Más PH para los GF** les da 2 o 4 veces más PH después de cada batalla. Los dos vienen **desactivados** y no están disponibles en la edición japonesa.
- **FPS por zona (experimental).** En **F8 → Pantalla**, las ciudades, el mapamundi y las batallas pueden tener cada uno su velocidad. Si el mapamundi va a cámara lenta en tu PC, pon solo ese a 30 FPS. De fábrica los tres siguen la velocidad general, y el mod nunca los cambia solo.
- **Fondos HD más ligeros.** El mod los lee en menos pasos y recuerda las últimas cuatro salas, así que preparar cada imagen llevó cerca de la mitad de tiempo en nuestra prueba. Comprobar el terreno en los bordes del mapamundi panorámico también cuesta menos.
- **Personajes en las ciudades a 60 FPS.** Corregidos los pasos de animación y los contactos entre personajes que quedaban de antes de una pausa o una recarga.

Gracias a [dafepro](https://github.com/dafepro), autor de los cambios de fondos y personajes y del código en el que se basan los trucos.

## Novedades de la versión 1.7.9 (Windows) y 1.7.9-deck.1 (Steam Deck)

- **Animaciones fluidas (opción nueva).** Suaviza los arranques, las paradas y los giros, y deja dirigir al personaje con el stick izquierdo entre las ocho direcciones de siempre. Viene **desactivada**: se activa en **F8 → Pantalla**. Necesita 60 FPS y no está disponible en la edición japonesa.
- **Menús en panorámico.** Las páginas mantienen su tamaño al abrir un submenú, el cursor y la habilidad en aprendizaje quedan alineados con su lista y el texto **PLAY** ya no se parte.
- **Datos del archivo.** La DLL del mod ahora muestra su autor y su versión en Windows.

Gracias a [dafepro](https://github.com/dafepro), autor de las animaciones y de los arreglos de los menús.

## Novedades de la versión 1.7.8 (Windows) y 1.7.8-deck.1 (Steam Deck)

- **Personajes en las ciudades.** A 60 FPS, los personajes que mueve una escena podían caminar y correr al doble de velocidad. Ahora van al ritmo original.
- **Diálogos.** Una pulsación rápida del botón de confirmar podía ignorarse a 60 FPS. Ahora siempre cuenta.
- **Viajes en tren.** El tren y la cámara daban saltos entre sí a 60 FPS. Ahora el viaje es fluido.
- **Menús en panorámico.** La página ya no se mueve al cambiar el cursor de sitio.
- **Arreglos menores.** El fondo HD mantiene su calidad mientras una escena se oscurece, y el terreno ya no desaparece en los bordes del mapamundi panorámico.

Gracias a [dafepro](https://github.com/dafepro), autor de todos estos arreglos. En la edición japonesa, los de personajes y diálogos aún no están disponibles.

## Novedades de la versión 1.7.7 (Windows) y 1.7.7-deck.1 (Steam Deck)

- **Combates aleatorios.** A 60 FPS el juego sorteaba los combates el doble de veces de lo debido, así que salían demasiados en el mapamundi, las ciudades y las mazmorras. Ahora aparecen al ritmo original.
- **Aviso cuando Steam deja el mod apagado (Windows).** En Steam, el mod solo funciona con la cuenta que compró el juego. Si la cuenta es otra, o Steam no responde, ahora lo dice en vez de quedarse apagado en silencio.

## Novedades de la versión 1.7.6 (Windows) y 1.7.6-deck.1 (Steam Deck)

- **Mucho más ligero con algunos controladores gráficos.** En algunos equipos NVIDIA, las batallas y el mapamundi podían quedarse cerca de 30 FPS. El mod preguntaba su estado al controlador cientos de veces por cuadro; ahora recuerda casi todo.
- **Mapamundi en ventanas 4:3.** Con el panorámico activado y una ventana 4:3, por ejemplo de 800×600, el mapamundi usaba un camino más lento. Ya no.
- **Humo y polvo en batalla.** Las nubes vecinas, como el polvo bajo los pies de Zell, ya no saltan una hacia otra.
- **Animaciones de personajes.** Las que avanzan en pasos impares, o hacia atrás, podían ir demasiado rápido a 60 FPS en las ciudades. Ahora conservan su velocidad.
- **Instalador de Steam Deck.** Si pregunta dónde está el juego, puedes elegir la biblioteca, cualquier carpeta dentro de ella o la raíz de la microSD.

## Novedades de la versión 1.7.5 (Windows) y 1.7.5-deck.1 (Steam Deck)

- **La velocidad que eliges se queda.** El mod podía pasar de 60 FPS al ritmo original tras unos segundos por debajo de 60. Ese cambio se ha eliminado: solo la cambias tú, en **Pantalla → Velocidad de cuadros**. Donde un equipo no llega a 60, ahora el juego va más lento; ahí elige 30 FPS.
- **Los 60 FPS en Steam Deck ya no figuran como experimentales**, y son el valor inicial si no había una velocidad guardada.
- **Busca actualizaciones cada 30 minutos.** El mod solo miraba si había una versión nueva al abrir el juego. Ahora vuelve a mirar cada media hora mientras juegas, sin interrumpirte. Si la hay, salen el aviso y el sonido del chocobo, y se repiten cada media hora hasta que la descargues.

## Novedades de la versión 1.7.4 (Windows) y 1.7.4-deck.1 (Steam Deck)

- **Batallas más ligeras, sobre todo en Steam Deck.** La 1.7.3 podía quedarse en 30 FPS en batalla con 60 elegidos. El mod consultaba la memoria del juego cientos de veces por cuadro y dibujaba cada cuadro una vez más para compararlo. Ahora consulta unas veinte veces y compara un cuadro por segundo una vez empezada la batalla.
- **Retratos en los menús panorámicos.** Algunos retratos de G.F. y Cambio salían demasiado anchos o fuera de sitio.
- **Tiempos de batalla en el registro.** Un reporte muestra ahora en qué se va el tiempo de cada cuadro de batalla.

## Novedades de la versión 1.7.3 (Windows) y 1.7.3-deck.1 (Steam Deck)

- **Las batallas ya no se ponen lentas al aparecer los personajes.** El mod preguntaba su estado al controlador gráfico muchas veces por modelo, y algunos equipos tardan en responder. Ahora lleva la cuenta él mismo.
- **Se retiró la antigua interpolación de cuadros.** Desde la versión 1.5 todos los cuadros los dibuja el motor. El código del método anterior ya no está en el mod.
- **La edición japonesa usa el motor a 60 FPS.** `FFVIII_JP.dll` corre a 60 FPS reales como los demás idiomas, y sus menús y paneles de batalla en pantalla ancha quedan bien colocados.

## Novedades de la versión 1.7.2 (Windows)

- **Opción de 30 FPS y ancho de menús por separado.** **Pantalla → Velocidad de cuadros** añade **30 FPS**. **Menú de batalla** y **Menús generales** eligen cada uno entre **Panorámico** y **Original (4:3)**.
- **Compatible con la edición de GOG.** El instalador pone el mod en **FINAL FANTASY VIII - REMASTERED** 1.0.3 de GOG con las mismas funciones que en Steam. [GOG para Windows](#gog-para-windows).
- **Inicio de batalla más seguro.** Las comprobaciones añadidas por el cierre en Steam Deck están también en la versión de Windows.

## Novedades en Steam Deck 1.7.2-deck.4

- **Vuelven los 30 FPS, y son los recomendados en la Deck.** **Pantalla → Velocidad de cuadros** ofrece **Original**, **30 FPS** y **60 FPS**. A 30, el motor dibuja las batallas el doble de veces que el original y deja ciudades y mapamundi en sus 30 de siempre. Es el valor inicial en una Deck sin velocidad guardada. Los 60 FPS siguen disponibles como experimentales.
- **Dos interruptores de menús separados.** **Menú de batalla** y **Menús generales** eligen cada uno entre **Panorámico** y **Original (4:3)**.
- **Confirmado en una Deck real:** el cierre al empezar una batalla quedó corregido en la 1.7.2-deck.3.

## Novedades en Steam Deck 1.7.2-deck.3

- **La causa real del cierre al empezar una batalla.** La 1.7.2-deck.2 no lo corrigió. El motor guarda su pila en un tipo de memoria que SteamOS describe de forma distinta a Windows; el mod la tomaba por memoria de solo lectura y dejaba de escribir en ella sin avisar, así que el motor recibía un valor equivocado. Ahora el mod reconoce esa memoria. El cierre se reprodujo en Windows describiendo la memoria como lo hace SteamOS y ya no ocurre; falta confirmarlo en una Deck real.
- **El paso a la batalla sigue en pantalla ancha.** Un vértice sin posición válida hacía que el mod descartara el cuadro entero y lo mostrara en 4:3. Ahora solo se omite esa pieza.

## Novedades en Steam Deck 1.7.2-deck.2

- **Primer intento con el cierre al empezar una batalla** (completado en la 1.7.2-deck.3). El reporte de un jugador mostró la causa: al comenzar la batalla, el mod pedía al motor un cuadro intermedio cuando los datos de pantalla del motor todavía no se podían usar. Ahora el mod comprueba antes esos datos y se salta ese cuadro. El cierre se reprodujo en un PC con Windows con el renderizador de Deck y ahí ya no ocurre; falta confirmarlo en una Deck real.
- **Sin cambios de FPS entre escenas.** La comprobación que devuelve una escena lenta al ritmo original del juego ya no actúa durante el paso del mapa a la batalla.

## Novedades en Steam Deck 1.7.2-deck.1

- **Reportar un error funciona en la Deck.** La fila abría un formulario en el navegador, que el Modo Juego no tiene. **Pantalla → Reportar un error** envía ahora desde el propio juego el registro de esta sesión y el de la anterior, y muestra **Sending…**, **Sent** o **Not sent**.
- **Un cierre deja una nota.** Si el juego se cierra con un error, el registro guarda qué falló y dónde. Algunas Deck se cierran al empezar una batalla: cuando ocurra, abre el juego de nuevo y elige **Reportar un error**, para poder encontrar la causa y corregirla. Corregido en la 1.7.2-deck.3.

## Novedades de la versión 1.7.1

- **Los fondos HD tienen su propio interruptor.** **Pantalla → Fondos HD** enciende o apaga los fondos prerrenderizados nítidos, y **Pantalla → Texturas HD** hace lo mismo con las texturas 3D. Cada uno funciona sin el otro y los dos cambian al instante. Vienen de la misma descarga.

## Novedades de la versión 1.7.0

- **Fondos prerrenderizados nítidos.** Los fondos de todas las ciudades, salas y caminos (848 campos) forman ahora parte de las texturas HD, a cuatro veces su tamaño. El mod sabe en qué campo está el juego, lee la imagen de ese campo de los archivos del propio juego y reconoce cada página del fondo por su dibujo, tenga los colores que tenga: los cielos que se mueven, las lámparas que parpadean y las escenas que la historia ilumina de otra forma conservan sus colores y su movimiento, con el detalle nítido encima. El juego pinta los fondos en un lienzo propio de 320 × 240; el mod agranda ese lienzo cuatro veces mientras las texturas HD están activas, para que el detalle llegue a la pantalla.
- **Paquete de texturas HD 3.** El paquete ocupa ahora 4,4 GB. Si ya lo tienes, **Pantalla → Texturas HD → Descargar actualización** baja solo los fondos, unos 1,7 GB, mientras el juego sigue usando el paquete que tiene. La misma fila sigue encendiendo o apagando todo al instante.
- **Probado en pocos lugares.** Los fondos se generaron para todo el juego, pero dentro del juego solo se comprobaron en la Base de Misiles y el Castillo de Artemisa, a 2560 × 1440. Si algún lugar muestra trozos borrosos o que no encajan, avisa de cuál.

## Novedades de la versión 1.6.2

- **Las texturas HD cambian al instante.** Al poner **Pantalla → Texturas HD** en Sí o No, el cambio se ve al cerrar el menú, en mitad de una batalla o de una zona. Antes solo aparecía cuando el juego cargaba otra zona u otra batalla. La primera vez que se descarga el paquete, las texturas siguen apareciendo cuando el juego carga la zona siguiente.

## Novedades de la versión 1.6.1

- **El suelo con el mismo detalle.** Con las texturas HD ya no hay trozos nítidos junto a trozos borrosos. Las texturas pequeñas con paleta propia (caminos, vías, sombras, el grupo en el mapamundi) ahora también se sustituyen; el suelo lejano del mapamundi sale de las mismas celdas que el cercano; cada baldosa de una familia (arena, hierba, tierra, roca) lleva el grano de la más detallada, sin cambiar color ni formas; los escenarios de batalla ya no muestran líneas donde se repite el cielo o el suelo; y el globo del mapamundi usa el mapa nítido.
- **Paquete de texturas HD 2.** Si ya tienes el paquete, la fila muestra **Pantalla → Texturas HD → Descargar actualización**: baja solo lo que cambió, unos 0,6 GB, mientras el juego sigue usando el paquete que tiene.
- **El modo acelerado del juego funciona con los 60 FPS.** El modo tres veces más rápido (el botón del stick izquierdo, F3 en teclado) no hacía nada con el motor a 60. Ahora va al triple en todas partes y vuelve a 60 FPS al apagarlo.
- **Cámara del mapamundi estable.** A 60 FPS la cámara subía y bajaba una y otra vez al caminar. Ahora se mueve a la velocidad del juego y se queda baja mientras caminas.
- **Barra del Renzokuken a 60 FPS.** La luz que cruza la barra avanza en cada cuadro. El momento de pulsar no cambia.
- **Mapa completo del mapamundi.** Conserva la pintura propia del mod con las texturas HD activadas.

## Novedades de la versión 1.6

- **Texturas HD como descarga opcional (Windows 1.6.0 y Steam Deck 1.6.0-deck.1).** **Pantalla → Texturas HD → Descargar** baja desde GitHub un paquete de 2,7 GB con texturas más nítidas para el 3D del juego: los 163 escenarios de batalla, enemigos, jefes, G.F., magias, personajes y armas, el terreno del mapamundi y los personajes 3D de las ciudades. Las texturas se ampliaron cuatro veces con IA (Real-ESRGAN) a partir de las del juego y se corrigieron para que, reducidas, den de nuevo la original.
- **Mientras juegas.** La descarga corre en segundo plano y la fila muestra el avance. **Intro** o **A** la pausa y la reanuda; si cierras el juego, sigue donde quedó la próxima vez. Cada parte se verifica con SHA-256 antes de guardarse. Al terminar, las texturas se activan sin reiniciar, a medida que el juego carga otra zona.
- **Sí o No.** Con el paquete instalado, la misma fila enciende o apaga las texturas HD sin reiniciar. Quien no lo descarga juega exactamente igual que antes.
- **Qué no cambia.** Los fondos prerenderizados de ciudades e interiores, los vídeos y los menús siguen como estaban. El mar animado del mapamundi y algunas texturas sueltas conservan la original.

## Novedades de la versión 1.5

- **El motor a 60 FPS sustituye a la generación de cuadros (Windows 1.5.0 y Steam Deck 1.5.0-deck.1).** **Pantalla → Velocidad de cuadros** ofrece **Original** o **60 FPS**. Con 60 FPS es el motor del juego el que corre a esa cadencia. [Explicación técnica](#el-motor-a-60-fps)
- **Ajustes guardados.** Si tenías 30, 90, 120 o Auto, el mod pasa a 60 FPS. Si tenías **Original**, se conserva.
- **Modelos de batalla a 60.** El grupo, los enemigos, los G.F. y los modelos adicionales, como Ángelo, se dibujan en cada cuadro con poses intermedias que calcula el motor.
- **Efectos de magia más suaves.** Las piezas de cada efecto se colocan en posiciones intermedias entre dos pasos de lógica.
- **Entrada a batalla.** El contador ya no cae a 15 FPS mientras se carga el combate. El destello de los encuentros del mapamundi ocupa todo el ancho en pantalla ancha.
- **Protección de ritmo.** Un momento de batalla demasiado pesado para 60 FPS se muestra a 30 mientras dura y vuelve a 60 por sí solo. Si el equipo o la pantalla no sostienen 60 FPS en general, el mod vuelve al ritmo original en ese tipo de escena en lugar de ralentizar el juego.
- **Mismo renderizador en Windows y Steam Deck.** Windows usa ahora el renderizador directo que ya empleaba la Deck.
- **Instaladores.** El instalador de Windows y el de Steam Deck reconocen todas las versiones publicadas y actualizan sobre cualquiera de ellas.

Probado en Windows en pantalla ancha con los límites de Squall, Zell, Irvine, Rinoa y Seifer, el menú del límite de Selphie, Sanctus, Fulgor, Meteo, Artema, Apocalipsis y Electro++, y los 16 G.F.; y en 4:3 con una batalla del mapamundi, Renzokuken, Shiva, los menús del juego y una partida de Triple Triad. La compilación de Deck ejecutó una invocación, un límite, una batalla del mapamundi y una partida de Triple Triad con el renderizador de Deck en un PC con Windows. Aún sin probar: una Steam Deck física, la edición japonesa y los vehículos del mapamundi.

<details>
<summary>Cambios de las versiones 1.4, basadas en interpolación de cuadros</summary>

- **Costa, cámara de batalla y barras (Windows y Steam Deck).** Al girar la cámara del mapamundi, el juego conserva terreno un poco más allá de los bordes superior e inferior. Si la interpolación fuera a abrir un hueco en la costa, el mod muestra el cuadro intacto del juego hasta el siguiente par. En batalla se comprueba a qué combatiente pertenece cada vértice después de reconstruir el movimiento y se respetan los cortes de plano cuando desaparece el escenario. La barra de combate toma el color del interior de cada pieza de su textura para evitar líneas en el relleno.

- **Transiciones y cámara en Windows.** El barrido de entrada usa la frecuencia de presentación elegida y conserva el fondo panorámico. Cuando un movimiento de cámara en 3D abriría un hueco estrecho en un borde, el renderizador corrige esa zona y mantiene interpolado el resto del movimiento. Las películas conservan su cadencia original.
- **Opciones de FPS en Windows.** El ajuste anterior Sin límite pasa a Auto. Los títulos, los menús, los resultados y Triple Triad siguen la frecuencia de presentación elegida.
- **Mallas de batalla.** Las capas de textura con mezcla aditiva y prueba de profundidad reciben la misma validación de vértices que las mallas opacas. Cuando un emparejamiento estiraría un triángulo entre dos actores, la malla afectada conserva su pose original durante ese intervalo.
- **Bordes verticales al mover la cámara.** Windows 1.4.24 comprueba los bordes superior e inferior del mapamundi y de las batallas durante la interpolación. Si un cuadro intermedio abriría un hueco, el mod muestra el cuadro del juego durante ese intervalo.
- **Cortes de cámara en batalla.** Windows 1.4.23 conserva los cambios de plano de las entradas de batalla y mantiene la interpolación durante los giros continuos. También detecta huecos pequeños en el borde inferior del escenario en pantalla ancha.
- **Transiciones y cinemáticas en pantalla ancha.** La vista anterior conserva su encuadre hasta que empieza a dibujarse la batalla. Las cinemáticas mantienen el encuadre nativo del vídeo, los modelos y las máscaras.
- **Interfaz de batalla en pantalla ancha.** El cronómetro queda alineado con las barras de turno a la derecha. El contador de munición y la barra de tiempo de Disparo también van a la derecha. El menú de combos de Duelo va a la izquierda y su cronómetro a la derecha.
- **Menús de batalla en pantalla ancha.** Los nombres se leen durante el cambio de página en Magia Azul. Las pruebas en Windows cubrieron los 16 hechizos de Magia Azul y los 8 tipos de munición.
- **Límites y destellos de batalla.** Los giros de cámara conservan la cobertura del escenario si un cuadro intermedio dejaría un hueco. Los efectos de fragmentación que ocupan toda la pantalla llegan a ambos bordes panorámicos. Probamos el límite de cada uno de los once personajes jugables en Windows.
- **Correcciones en batallas panorámicas.** El cursor queda junto al comando en batallas con cronómetro. El nombre, los PV y la barra de carga del GF quedan alineados, y los destellos, las distorsiones y los fondos de invocación que cubren la pantalla se extienden a ambos bordes. [Incidencia #2](https://github.com/Faga250885/FF8-Reborn/issues/2)
- **FPS automáticos en Windows.** En **Pantalla → Velocidad de cuadros** puedes elegir Auto, Original, 30, 60, 90 y 120 FPS. El objetivo de 120 FPS es experimental tanto en Auto como en modo manual.
- **Zoom y giros de cámara en batalla.** Windows 1.4.22 interpola la geometría 3D con la profundidad de cámara para evitar el estiramiento por perspectiva en los cuadros generados. Se conservan las poses originales y la posición del HUD.
- **Soporte completo de idiomas.** Windows **v1.4.14** y Steam Deck **v1.4.0-deck.20** traducen las tres secciones del menú, los filtros, las confirmaciones y los avisos en pantalla. En Windows probamos F8 en los seis idiomas y comprobamos que el cambio entre panorámico y 4:3 se aplica en vivo en el mapamundi. [Ver la galería de idiomas](docs/GALERIA.md#menu-languages)
- **Menú clásico.** Las secciones están arriba y la activa permanece resaltada. Pulsa arriba desde la primera opción para llevar la manito a las secciones, elige con izquierda o derecha y abre con A o Intro. Al recorrer las opciones, L1 y R1 cambian de sección inmediatamente. La ayuda muestra iconos de la cruceta y los botones.
- **Resolución automática del filtro.** Cada perfil elige la resolución de su señal según la ventana del juego. Izquierda o derecha la ajustan de 5 en 5 líneas. Intro o A vuelve a Auto. Los nueve controles de porcentaje se ajustan de 10 en 10.
- **Difuminado lateral.** Se corrigió la línea oscura que aparecía entre el margen izquierdo y el escenario prerenderizado a 1280×800. El difuminado ahora se alinea con el borde que dibuja el juego.
- **Actualizaciones desde Windows y Steam Deck.** Al iniciar el juego, FF8 Reborn consulta una vez el canal de su plataforma. Cuando hay una versión nueva, aparece un aviso azul arriba a la izquierda y suena el canto breve de un Chocobo. Suena una vez por versión en cada sesión de juego. El aviso permanece diez segundos y se desvanece en dos. Abre el menú con **F8** o **Select + Start** para ver la versión instalada y la disponible. Elige **Download update** cuando quieras instalarla.
- **Filtros adaptados a tu resolución.** El mismo perfil ajusta el muestreo y la rejilla CRT para Steam Deck a 720p/800p, Full HD a 1080p, QHD a 1440p y 4K a 2160p. **Screen filter → Output tuning** muestra la resolución activa. Cada perfil tiene su propia intensidad de **Motion blur**, ajustable del 0 % al 100 % en pasos de 10.
- **Rendimiento en Steam Deck.** El modo de 30 FPS usa los cuadros nativos en ciudades y mapamundi e interpola las batallas. Las pruebas de juego en una Deck física confirmaron 30 FPS estables en esas escenas. El ajuste experimental de 60 FPS puede alcanzar esa cadencia en Deck. Al girar hacia un horizonte lejano y en algunas batallas todavía se han observado caídas. Windows también incorpora parte de las optimizaciones de renderizado.
- **Batallas y transiciones en pantalla ancha.** Los destellos llegan a ambos bordes incluso cuando el juego los dibuja por partes. Lo comprobamos en Galbadia con «¡Ángelo al ataque!» de Rinoa. Las pantallas de experiencia, objetos y puntos de habilidad aprovechan el alto disponible y dejan espacio para las ayudas activas. La escena conserva su tamaño al entrar a Triple Triad. Al mover la cámara en batalla, la interpolación comprueba si se forman triángulos que unen combatientes distintos.

En 66 pares de cuadros de batalla grabados, la comprobación detectó triángulos estirados en 21 pares con la versión anterior y en cero tras el cambio. Se conservó el movimiento interpolado del 99,1 % de los vértices que ya lo tenían. Los paneles de experiencia y objetos se midieron en una batalla real a 2560 × 1440.

En pantalla ancha, las dos pantallas de título aprovechan la altura disponible. En el título negro, las llamas dibujadas para cada lateral se extienden hasta los bordes y se funden junto al emblema original. El fondo del título blanco ocupa todo el ancho y ambos logos conservan sus proporciones. La selección de ranura y la lista de partidas se ajustan como el menú del juego.

</details>

## Funciones generales

[![Pantalla ancha, mapa y laterales difuminados](docs/images/features.gif)](docs/GALERIA.md#features)

[Ver las capturas, la medición de FPS y los ejemplos a tamaño completo](docs/GALERIA.md#features).

La animación se grabó con la versión 1.4, que todavía ofrecía un objetivo de 120 FPS.

## Steam Deck (SteamOS)

| Cadencia | Ciudades y mapamundi | Batallas |
| --- | --- | --- |
| **Original** | El juego dibuja a su ritmo habitual, normalmente unos 30 FPS. | El juego muestra el combate a su ritmo habitual, normalmente unos 15 FPS. |
| **30 FPS** | El juego dibuja a su ritmo habitual, unos 30 FPS. | La lógica sigue a 15 pasos por segundo y el motor dibuja 30 cuadros por segundo con una pose intermedia. |
| **60 FPS** (predeterminada en instalaciones nuevas) | El motor del juego corre a 60 pasos por segundo. | La lógica sigue a 15 pasos por segundo y el motor dibuja 60 cuadros por segundo con poses intermedias. |

La Deck usa el mismo motor a 60 FPS que Windows. [Cómo funciona](#el-motor-a-60-fps). Las películas mantienen su cadencia original. La versión 1.9.2-deck.1 se probó con el renderizador de Deck en Windows; versiones 1.7 anteriores ya se han jugado en una Deck física. Si la consola no sostiene 60 FPS, por ejemplo con su límite en 40 FPS, el juego va más lento; en ese caso elige 30 FPS.

### Instalar o actualizar en Steam Deck

Si tienes la versión **1.4.0-deck.1** o posterior, pulsa **View + Menu → Check for updates → Download update**. Cuando aparezca **Update ready**, cierra FFVIII y su lanzador y vuelve a abrir el juego. Si ya tenías seleccionado **Original**, se conserva; si tenías 30 o 60 FPS, también. Para instalar por primera vez, sigue estos pasos.

1. Instala **FINAL FANTASY VIII Remastered** en Steam. Cierra el juego y su lanzador.
2. Cambia al modo Escritorio y descarga [FF8-Reborn-Deck-Setup](https://github.com/Faga250885/FF8-Reborn/releases/download/v1.9.2-deck.1/FF8-Reborn-Deck-Setup).
3. En Dolphin, haz clic derecho sobre el archivo. En **Propiedades → Permisos**, marca **Es ejecutable** y pulsa **Aceptar**.
4. Abre el archivo con doble clic y pulsa **Install**. Cuando termine, vuelve al modo Juego y abre FFVIII desde Steam. Pulsa **Vista + Menú** a la vez para abrir los ajustes del mod.

El instalador reconoce las bibliotecas de Steam, incluidas las de la microSD. Si te pide localizar una biblioteca, elige la carpeta que contiene `steamapps`. Para quitar el mod, cierra el juego, abre de nuevo el instalador y elige **Uninstall**. La interfaz usa Python 3.8 o superior y Zenity. También está disponible el [instalador de línea de comandos](https://github.com/Faga250885/FF8-Reborn/releases/download/v1.9.2-deck.1/FF8-Reborn-Deck.pyz).

Si acabamos de publicar una versión y ves **Up to date**, compara **Display → Installed version** con la versión de Steam Deck que aparece arriba. GitHub puede tardar unos minutos en mostrarla al juego. Pulsa **Check for updates** de nuevo. Si la fila cambia a **Download update**, pulsa **A** otra vez para descargarla. También puedes cerrar FFVIII y usar **Update or repair** en el instalador de modo Escritorio para actualizar conservando tus ajustes.

Para usar solo los filtros, abre el panel del mod con **Vista + Menú**. Selecciona **Original** en **Frame rate**, **Original (4:3)** en **Aspect ratio** y **Original** en **Full-screen map**. Después elige el filtro gráfico que prefieras.

## GOG para Windows

El mod funciona en la edición de GOG, versión 1.0.3 (español, inglés, francés, alemán e italiano), desde la 1.7.2. El instalador encuentra el juego por sí solo. Si detecta las dos tiendas, elige **Steam** o **GOG** en la parte superior de la ventana. Abre el juego como siempre.

El motor de GOG es el mismo que el de Steam salvo la carpeta de partidas y una llamada a Steam, así que todas las funciones son iguales. Se probó en el título, al cargar una partida, en el mapamundi y en una batalla. El juego guarda las partidas de GOG en `Documentos\My Games\FINAL FANTASY VIII Remastered\GOG\0\game_data\user\saves`; los archivos `.ff8` de la edición de Steam se cargan ahí.

## Requisitos para Windows

FF8 Reborn aún no tiene una CPU o GPU mínima medida para 60 FPS. Con el motor a 60, el equipo dispone de 16,7 ms por cuadro. En un Ryzen 5 7600X con una RTX 5070 a 1280 × 720, el trabajo añadido por cuadro en batalla fue de 0,5 a 2,7 ms para volver a dibujar la escena y 0,2 ms de media para los efectos de magia. Si tu equipo no sostiene 60 FPS, el juego va más lento; elige 30 FPS.

- Un PC con Windows y **FINAL FANTASY VIII Remastered**: la [edición de Steam (app 1026680)](https://store.steampowered.com/app/1026680/FINAL_FANTASY_VIII__REMASTERED/), con la cuenta propietaria, o la [edición de GOG](#gog-para-windows).
- La edición compatible para Windows con `FFVIII_EFIGS.dll`. El instalador comprueba el motor y la DLL de audio original. La edición de PC de 2013 y la de PlayStation usan otros motores.
- En Steam, inicia el juego desde Steam. Al arrancar, el mod comprueba la aplicación, la licencia y la cuenta propietaria. Una copia prestada o de fin de semana gratuito no activa el mod. La descarga contiene únicamente el mod.
- Para 60 FPS, usa una pantalla de al menos 60 Hz. A menos de 60 Hz el juego va más lento; elige 30 FPS.

## Instalar y jugar

1. Instala el juego desde Steam o GOG y cierra tanto FFVIII como su lanzador.
2. Descarga y ejecuta **[FF8-Reborn-Setup.exe](https://github.com/Faga250885/FF8-Reborn/releases/latest/download/FF8-Reborn-Setup.exe)**. Este instalador contiene el mod completo. Puedes usarlo sin un gestor de mods ni Lossless Scaling.
3. Revisa **Game folder**. Si hace falta, usa **Browse** y elige la carpeta del juego. Steam la abre desde **Administrar → Ver archivos locales**.
4. Pulsa **Install**. El instalador conserva una copia de la DLL de audio original.
5. Abre el juego desde Steam o GOG. Pulsa **F8** o **Select + Start** para abrir el menú del mod.

![Instalador de FF8 Reborn](docs/images/installer.png)

[Ver el menú actual, los avisos y las pantallas de actualización](docs/GALERIA.md#settings-menu).

**60 FPS** es el ajuste inicial en una instalación nueva, en Windows y en Steam Deck. El mod nunca cambia tu elección por su cuenta. Si tenías guardado **Original**, 30 o 60, se conserva; 90, 120 o Auto de versiones anteriores pasan a 60 FPS. Puedes cambiarlo en cualquier momento en **Pantalla → Velocidad de cuadros**; se aplica al instante, sin reiniciar.

## Opciones

| Opción del menú | Para qué sirve |
| --- | --- |
| Frame rate | Elige **Original**, **30 FPS** o **60 FPS**. Es el propio motor del juego el que corre o dibuja a esa cadencia; no se generan cuadros. Se mantienen los tiempos de animación y de entrada en combate. Triple Triad se muestra a 60 tanto con 30 como con 60. Los vídeos conservan su cadencia. |
| Towns, World map y Battles (Ciudades, Mapamundi y Batallas, experimental) | Da a cada tipo de escena su propia velocidad. **Same** (Igual, predeterminado) sigue la de **Frame rate**. Ciudades y mapamundi admiten **30** o **60 FPS**; las batallas, además, **Original** (15 FPS). Es útil en PC modestos: si el mapamundi va a cámara lenta, pon solo ese a 30. El mod nunca cambia estas opciones por su cuenta. |
| HD textures | Paquete opcional de texturas más nítidas para el 3D y los fondos prerrenderizados. **Descargar** lo baja desde el menú (4,4 GB libres en la carpeta del juego); después la fila pasa a **Sí** / **No**. [Detalles](#novedades-de-la-versión-16) |
| HD backgrounds | Con el paquete instalado, pone los fondos prerrenderizados nítidos en **Sí** / **No** por separado, sin reiniciar. |
| Smooth Field Animations (Animaciones fluidas) | **Activado** por defecto. Suaviza los arranques, las paradas y los giros en los escenarios y permite moverse en direcciones intermedias con el stick izquierdo. La cruceta y el teclado conservan sus controles habituales. Requiere **60 FPS** a velocidad normal en las versiones en español, inglés, francés, italiano o alemán. También permite caminar en cualquier ángulo por el mapamundi con el stick izquierdo, a pie y a la velocidad de siempre; ahí funciona con cualquier velocidad de cuadros. |
| World map camera (Cámara del mapamundi) | **Stick derecho** por defecto: tienes la cámara de un juego moderno, a pie: la giras libremente, miras desde arriba o desde el suelo hacia el cielo, y la acercas con L2 (LT) o la alejas con R2 (RT). Nunca atraviesa el suelo ni las montañas: mira desde más arriba o se acerca a Squall, y vuelve con suavidad. Los botones que giran la cámara siguen funcionando y los vehículos conservan su cámara. Mientras está activa, R2 hace zoom en lugar de cambiar entre la vista cercana y la lejana; elige **Original** para volver a la cámara del juego. No está disponible en la edición japonesa. |
| World map characters (Personajes del mapa) | **Original** por defecto. **Experimental** pone a Squall, Zell y Selphie los modelos que tienen en los pueblos mientras caminan por el mapamundi. El cambio es inmediato y los modelos se leen de tu propia copia del juego. |
| FPS counter | Muestra los FPS arriba a la izquierda con tipografía pixelada. Elige **Off** (predeterminado), **Small**, **Medium** o **Large**. Cuenta los cuadros que presenta el juego y actualiza la cifra aproximadamente dos veces por segundo. |
| Aspect ratio | **Widescreen (experimental)** amplía la cámara de batallas y mapamundi. **Original (4:3)** recupera el encuadre original. |
| Battle menus | Con la imagen panorámica, **Widescreen** lleva los comandos, nombres y VIT a los bordes. **Original (4:3)** los deja en el centro, como en el juego. |
| General menus | La misma elección para todo lo demás: menú principal, objetos, tiendas, resultados de batalla, título, pantallas de guardado y minimapa. |
| Blurred sidebars | Disponible en todos los escenarios prerenderizados en pantalla ancha. Rellena los márgenes con colores de la escena, incluidos los personajes cerca de los bordes. Deling se muestra como ejemplo. |
| Full-screen map | Alterna entre el mapa **Original** y el atlas ilustrado **Reborn**. El mapa completo queda centrado y conserva sus proporciones. |
| Screen filter | Permite elegir un perfil y ajustar resolución, pixelado, líneas de barrido, máscara RGB, resplandor, tramado PS1, suavizado de bordes y desenfoque de movimiento. Los controles disponibles dependen del tipo de filtro. |
| Cheats: Draw up to 100 (Trucos: Extraer hasta 100) | **Desactivado** por defecto. Si la extracción para guardar sale bien, el personaje recibe esa magia hasta llegar a 100. No cambian los fallos, lanzar la magia al momento ni extraer GF. |
| Cheats: More AP for GFs (Trucos: Más PH para los GF) | **Desactivado** por defecto. Multiplica por **2** o por **4** los PH que ganan los GF en batalla. La EXP no cambia. Ninguno de los dos trucos está disponible en la edición japonesa. Ambos se basan en el código de [dafepro](https://github.com/dafepro). |

## Filtros gráficos

Abre el menú con **F8** o **Select + Start** y mira **Screen filter → Output tuning**. FF8 Reborn lee las dimensiones en píxeles de la ventana del juego y adapta el filtro elegido mientras juegas. Al redimensionar la ventana o conectar la Steam Deck a un monitor, el ajuste se actualiza si cambia la resolución de salida del juego. Tu perfil y los valores guardados en Custom se conservan al cambiar de pantalla.

| Ejemplo de resolución del juego | Ajuste interno |
| --- | --- |
| 1280 × 720 o 1280 × 800 (Steam Deck) | 720p / 800p |
| 1920 × 1080 (Full HD) | 1080p |
| 2560 × 1440 (QHD) | 1440p (2K) |
| 3840 × 2160 (4K UHD) | 2160p (4K) |

<details>
<summary>Ver Output tuning en el panel a 1280 × 800</summary>

![El filtro FF8 Reborn en Auto con 265 líneas en una ventana de 1280 × 800](docs/images/settings-filter.png)

</details>

La línea muestra el tamaño real de la ventana del juego. El juego elige el ajuste interno según la altura, también en pantallas ultrapanorámicas. Pasa al siguiente nivel a partir de 940, 1260 y 1800 píxeles de alto. Por ejemplo, una ventana de 1920 × 1080 sobre un monitor 4K usa el ajuste de 1080p. **Vertical resolution** controla las líneas de la señal simulada y sigue siendo ajustable en cada nivel.

En 720p, 800p y 1080p, el filtro CRT estándar reduce el contraste de la máscara RGB y los filtros de televisor mantienen los fósforos lo bastante anchos como para distinguirlos. En 1440p se conserva el aspecto de referencia. En 4K, el patrón RGB crece con la imagen y el filtro toma muestras de una zona más amplia de cada píxel simulado.

Elige **Screen filter → Profile → Off** para apagar todos los efectos del filtro, incluido el desenfoque de movimiento y la simulación de televisor. Cada perfil elige su propio método de dibujo. Los controles inactivos se atenúan y el cursor los salta.

Activa **TV simulation** para ajustar los tres controles que tiene debajo. **Screen pattern** elige el patrón de fósforos de color del tubo, **Pattern strength** regula cuánto se ve y **Pattern sharpness** ajusta lo suave o definido que se ve ese patrón. La simulación viene encendida en los perfiles Sony Trinitron y los dos RCA. En los demás perfiles de fábrica, incluido **HD Blend**, viene apagada. Elige **Create a custom copy** o **Save my changes** para guardar tu combinación.

**Vertical resolution** empieza en **Auto**. La tabla muestra la altura de la señal que simula cada perfil. PS1 Digital y los perfiles de televisor y monitor clásicos toman como referencia el modo de 240 líneas sin entrelazado de PlayStation. PS1 Sharp y HD Blend muestran más detalle conforme aumenta la altura disponible. [Manual de hardware de Sony PlayStation, capítulo 3](https://psx.arthus.net/sdk/Psy-Q/DOCS/Devrefs/Hardware.pdf).

| Filtro | 720p | 800p (Deck) | 1080p | 1440p | 2160p |
| --- | ---: | ---: | ---: | ---: | ---: |
| PS1 Digital, PS1 · RGB Monitor, PS1 · CRT TV, Sony Trinitron, RCA Precision In-Line, RCA CT-100 | 240 | 240 | 240 | 240 | 240 |
| Soft CRT, PS1 Backgrounds, FF8 Reborn (recommended) | 240 | 265 | 320 | 320 | 320 |
| PS1 Sharp | 240 | 265 | 360 | 480 | 480 |
| HD Blend | 320 | 320 | 360 | 480 | 720 |

Con **Vertical resolution** seleccionado, pulsa izquierda o derecha para probar un valor manual de 120 a 720 líneas en pasos de 5. Pulsa Intro o A sobre la misma fila para volver a Auto. Elige **Create a custom copy** o **Save my changes** para guardar el ajuste. Los perfiles personalizados que ya tenías guardados conservan su resolución manual al cambiar de pantalla o redimensionar la ventana.

Tres perfiles de televisor simulan cómo el haz ilumina los fósforos del tubo. **Sony Trinitron KV-27FS100** usa franjas RGB continuas, **RCA Precision In-Line** usa ranuras escalonadas y **RCA CT-100** usa puntos agrupados en triángulos. En el panel puedes graduar **RGB mask** para distinguir más o menos el fósforo y **Scanlines** para ajustar la separación visible entre líneas. [Comparar los tres a resolución completa](docs/GALERIA.md#televisores).

[![Los ocho filtros anteriores y la vista sin filtro frente al Hotel Galbadia](docs/images/filters.gif)](docs/GALERIA.md#filters)

[Abrir las capturas originales de todos los filtros a 2560 × 1440](docs/GALERIA.md#filters).

**FF8 Reborn (recommended)** combina líneas de barrido y tramado suaves con hasta 320 líneas simuladas. **HD Blend** conserva una apariencia de mayor resolución. Compara colores cercanos a dos distancias, suaviza los cambios bruscos de color y limita la variación de brillo en los detalles finos. Puedes graduarlo con **Edge smoothing**. [Comparar todos los perfiles frente al Hotel Galbadia](docs/GALERIA.md#hd-blend).

También puedes elegir **PS1 Digital**, **Soft CRT**, **PS1 · RGB Monitor**, **PS1 Backgrounds**, **PS1 · CRT TV**, **PS1 Sharp** u **Off**.

### Desenfoque de movimiento por filtro

En **Screen filter → Motion blur**, usa izquierda o derecha para ajustar la intensidad en vivo de **Off** a **100 %** en pasos de 10. El efecto sigue a los personajes y los giros de cámara en ciudades, mapamundi y batallas. Estos valores dan a cada filtro su aspecto inicial.

| Desenfoque de fábrica | Filtros |
| --- | --- |
| Apagado | Off, PS1 Digital |
| 10 % | PS1 · RGB Monitor, PS1 Sharp, HD Blend, Sony Trinitron KV-27FS100 |
| 20 % | PS1 Backgrounds, FF8 Reborn (recommended), RCA Precision In-Line |
| 30 % | Soft CRT, PS1 · CRT TV |
| 40 % | RCA CT-100 |

## Menú y atajos

Abre el menú con **F8** o **Select + Start**. **Display** reúne las opciones de pantalla del juego, **Screen filter** los perfiles de imagen y **Menu settings** el tamaño del menú del mod. **Cheats** (Trucos) guarda ayudas opcionales que cambian la dificultad, todas apagadas por defecto. Ajusta **Menu size** del 70 % al 150 % en pasos de 10. Pulsa Intro o A sobre esa fila para volver al 100 %. El tamaño cambia en vivo y se guarda por separado de los perfiles de filtro.

Dentro del juego, la manito de 16 × 16 píxeles de FFVI señala la opción activa. El instalador usa el puntero del escritorio y resalta el botón que tiene el foco. El aviso de actualización reproduce una sola llamada de Chocobo de FFVII que dura 0,72 segundos. [Hoja de sprites de FFVI](https://www.spriters-resource.com/snes/ff6/asset/54693/) · [Grabación del Chocobo de FFVII](https://ffc.rpgclassics.com/low/species/chocobo.shtml).

| Acción | Teclado | Mando XInput / Steam Input |
| --- | --- | --- |
| Abrir el menú | F8 (fijo) | Mantén Select y pulsa Start (Vista + Menú en Xbox y Steam Deck) |
| Filtro de fábrica anterior / siguiente durante la partida | — | Mantén Select y pulsa LB / RB (L1 / R1) |
| Ir a las secciones superiores y mostrar la siguiente / anterior | Tab / Mayús + Tab | Cruceta arriba desde la primera fila, luego izquierda / derecha |
| Cambiar de sección directamente al recorrer las opciones | — | LB / RB (L1 / R1) |
| Bajar de las secciones a las opciones / volver a donde estabas | Abajo o Intro / Esc | Cruceta o palanca izquierda abajo, o A / B |
| Recorrer las opciones | Arriba / Abajo | Cruceta o palanca izquierda arriba / abajo |
| Cambiar un valor o perfil | Izquierda / Derecha | Cruceta o palanca izquierda a los lados |
| Ejecutar la acción seleccionada | Intro | A |
| Cerrar el panel o revisar los cambios pendientes del filtro | Esc | B |

**Select es el modificador de los atajos predeterminados.** Mantenlo pulsado mientras das toques a L1 o R1 para comparar perfiles. Cada toque cambia un filtro y muestra brevemente su nombre arriba a la izquierda. Si sigues manteniendo Select y pulsas Start, se abre el menú. Una pulsación de Select por sí solo conserva su función en el juego al soltarlo.

En **Menu settings**, elige **Open menu**, **Previous filter** o **Next filter** y pulsa A o Intro. Suelta el botón con el que iniciaste la grabación y mantén uno o dos botones del mando durante un segundo. Un toque breve a B o la tecla Esc cancela la grabación. Pulsa izquierda sobre una de esas filas para recuperar su combinación predeterminada. Cada acción se configura por separado. En el teclado, F8 siempre abre el menú.

Los porcentajes del filtro se ajustan de 10 en 10 con el teclado o el mando. Un valor guardado como 32 % se conserva hasta que lo toques. Derecha lo lleva a 40 % e izquierda a 30 %.

Las opciones de pantalla y el tamaño del menú se guardan al cambiarlos. Al editar un filtro, el perfil aparece como **Custom (preview)**. Si cierras el menú con cambios pendientes, puedes guardarlos en **Custom**, descartarlos o seguir editando. Elegir otro perfil con izquierda o derecha descarta la vista previa. El juego recuerda el último perfil seleccionado.

Para conservar los cambios, elige **Create a custom copy**, **Save to my custom profile** o **Save my changes**, según tengas ya una copia personal. **Restore filter defaults** te permite probar los valores de fábrica del filtro base antes de decidir si quieres guardarlos.

[Ver el menú y los controles de filtro a resolución de Steam Deck](docs/GALERIA.md#settings-menu).

## Actualizar, desinstalar y resolver problemas

- **Actualizar desde el juego.** Elige **Download update** en **Display**. La barra muestra la descarga, la verificación y el guardado. Cuando aparezca **Update ready**, **Later** te permite seguir jugando. Una vez guardada la partida, elige **Close game now** y abre FFVIII otra vez desde Steam para aplicar la actualización. Si elegiste Later, puedes volver a **Update ready** cuando quieras.
- **Primera actualización desde una versión anterior.** Instala una vez la versión 1.4.0 de Windows o la 1.4.0-deck.1 de Steam Deck (o posterior) para añadir la opción al menú. Las siguientes actualizaciones usan automáticamente el canal estable de Windows o el experimental de Steam Deck. En Deck funciona desde el modo Juego. La consulta necesita internet y la descarga necesita permiso de escritura en la carpeta del juego. El instalador también sirve para reparaciones.
- **Desinstalar.** Cierra FFVIII y el lanzador, selecciona la carpeta del juego en el instalador y pulsa **Uninstall**. Se verifica y restaura la DLL original y se borra el paquete de texturas HD si lo descargaste. La instalación no modifica las partidas.
- **F8 no responde.** Dale el foco a la ventana del juego y ábrelo desde la cuenta de Steam propietaria. En el mando, mantén Select y pulsa Start o usa tu atajo guardado. Si tu mando no ofrece XInput, usa una distribución de mando en Steam Input.
- **DLL inesperada o motor incompatible.** Comprueba la edición y la carpeta. Si otro mod utiliza `libvgmstream.dll`, retíralo con sus propias instrucciones antes de instalar FF8 Reborn.
- **Informar de un fallo visual.** Indica lugar, tipo de escena, FPS elegidos, formato de pantalla y filtro. Añade una captura si es un defecto fijo o un vídeo corto si ocurre en movimiento. [Abrir una incidencia](https://github.com/Faga250885/FF8-Reborn/issues).

## Proyecto

Abre **Pantalla → Reportar un error** en Windows o Steam Deck. Describe el problema y elige el registro de la sesión actual o anterior. Puedes revisar el adjunto y dejar un correo para recibir respuesta. Pulsa **Enviar reporte por correo** para enviar el formulario y el registro elegido directamente al responsable del mod a través del servicio de correo de Dashdoce. También puedes guardar una copia local. El formulario muestra la ubicación del registro y permite descargar el texto revisado antes de enviarlo. [Configuración del envío](support/README.md)

Creado por **Faga12**. FF8 Reborn es un proyecto de aficionados independiente. FINAL FANTASY VIII Remastered pertenece a sus respectivos titulares. [Código del renderizador](src/) · [Código del instalador](installer/) · [Compilación y verificación de la descarga](docs/BUILD.md) · [Versiones y sumas SHA-256](https://github.com/Faga250885/FF8-Reborn/releases).

La tipografía del menú utiliza **Reactor7**, de Caveras, bajo [CC BY-NC-SA 3.0](installer/Reactor7-LICENSE.txt).
