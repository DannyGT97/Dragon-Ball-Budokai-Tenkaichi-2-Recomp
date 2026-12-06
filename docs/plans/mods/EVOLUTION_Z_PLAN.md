# Evolution Z, Custom y datos por luchador

Análisis estático y comparación de guardados, 2026-12-06. Los términos **MEDIDO** y **SUPUESTO** indican el nivel de evidencia. No se modificaron el juego, el mod, el runtime ni los guardados.

## A. Listas de Evolution Z y Custom

### A.1 y A.2. Construcción de la lista

**MEDIDO — lista de personajes de la pantalla investigada.** En el overlay `DBZP.BIN`, la preparación `0x3DCAe0` recibe el argumento `2`, descomprime el recurso asociado y obtiene punteros a sus partes. `0x3DC998` recorre **como máximo 0x82 (130) entradas** de una tabla cargada desde una parte del recurso; el primer entero de esa tabla limita cuántas procesa realmente. Filtra cada número de luchador con el registro del guardado: lee el `int16` en el registro +2 y acepta la entrada si es mayor que cero. No consume el roster de 84 espacios de `ZS2US_1.AFS` entrada 1351 parte 10, ni la tabla de 140 registros de `progress_chara_param.dat` (entrada 2170). El archivo/parte y el formato de cada entrada aún no se identificaron.

**MEDIDO — entrada y navegación.** El bucle de pantalla está en `0x3DE7C0`; inicializa con `0x3DCAe0(2)`. La construcción enlazada de los personajes está en `0x3DC998`. El dibujado principal es `0x3DD160`; la entrada, selección y paginación están en `0x3DDE30` y las rutinas invocadas por el bucle `0x3DC5E0`. El estado reserva `0x774` bytes, crea una lista en memoria y mantiene su cabeza, cuenta y cursor en campos del estado.

**MEDIDO — recursos gráficos.** La preparación toma varias partes de un recurso descomprimido y la rutina de selección busca una imagen mediante una tabla de desplazamientos indexada por luchador. Los nombres se solicitan mediante recursos de texto de la interfaz. **No se ha identificado el nombre del archivo/parte ni se ha probado qué parte contiene iconos, nombres o imágenes.** Las referencias visibles en el decompilado son las partes y punteros que `0x3DCAe0` prepara, además del acceso indexado de `0x3DDE30`; no hay evidencia suficiente para equipararlas a la entrada 1351, a la 2170 o al retrato del HUD.

**MEDIDO — dos ramas del mismo overlay.** El controlador `0x3DF9E8` procesa los estados `0x2B` a `0x2F`. En estado `0x2C` llama a `0x3DE7C0(2)` y en `0x2D` a `0x3DF8C8(3)`. La preparación de la segunda rama es `0x3DEC38`; reserva un estado de `0x108` bytes y carga 12 partes del recurso. La rama contiene navegación/paginación propia. Sin la tabla de cadenas que da nombre a esos estados no asigno con certeza `0x2C` o `0x2D` a Evolution Z o Custom.

| Pregunta | Resultado |
| --- | --- |
| ¿La lista proviene de la tabla de 84 slots? | **MEDIDO: no** en el constructor `0x3DC998`; recorre otra tabla con hasta 130 entradas. |
| ¿Proviene de `progress_chara_param.dat`? | **MEDIDO: no** en ese constructor; su filtro se hace contra el guardado. |
| ¿Usa el número de personajes como límite? | **MEDIDO: máximo 130 entradas** (`0` a `129` según índice de bucle); el entero inicial de la tabla da el conteo efectivo. El orden de esas entradas está en el recurso. |
| ¿Incluye luchadores 134–139? | **MEDIDO: no se pueden añadir por encima de la tabla actual** sin repoblarla o ampliar su límite. |
| ¿Incluye números >=140? | **MEDIDO: no se pueden añadir por encima de la tabla actual** sin repoblarla o ampliar su límite. |
| ¿Tiene espacio nativo para una fila de reserva? | **SUPUESTO: posible con extensión de memoria**, pero habría que ampliar la tabla enlazada, el contador, el cursor y las rutinas de dibujado/navegación. No hay un espacio de reserva probado en los arrays actuales. |

### A.3. Extensión propuesta y comparación con la reserva del selector

**MEDIDO:** `reserve_slots.cpp` amplía el selector de luchadores y los paquetes visuales que este consume. Su fila adicional se agrega a una lista cuyo formato/estado ya se conoce; no demuestra que las pantallas de Evolution Z/Custom tengan hueco equivalente. Aquí `0x3DC998` lee una tabla distinta y termina en un máximo de 130 posiciones; la pantalla mantiene además una lista enlazada y una paginación propia.

**SUPUESTO — puntos candidatos, no hooks aprobados:**

1. `0x3DCAe0`: preparación y recursos; permitir un recurso/lista extendidos o reservar memoria.
2. `0x3DC998`: después de crear la lista base, anexar las entradas extra y actualizar cabeza, enlaces y cuenta.
3. `0x3DD160`: dibujar los iconos/textos nuevos y respetar los accesos indexados por número.
4. `0x3DDE30` y las rutinas de movimiento desde `0x3DC5E0`: permitir selección, páginas y límites para la lista extendida.
5. `0x3DEC38`, `0x3DF8C8` y el dispatcher `0x3DF9E8`: investigar y extender también la rama hermana si corresponde a Custom.

**Riesgos:** buffers de lista, vínculos y recursos indexados fuera de tamaño; contador usado como cantidad y como límite de selección; paquetes gráficos que no tienen entradas para los nuevos números; cambios en estados compartidos con otras pantallas. Antes de una implementación hay que identificar la tabla de recursos real y comparar el estado en memoria de ambas ramas.

### A.4. Retrato del HUD de batalla

**MEDIDO:** los luchadores añadidos por el mod no muestran su retrato correcto; el [plan de roster](ROSTER_PLAN.md) registra que se ve el retrato de otro luchador. El decompilado revisado en este análisis no permitió localizar de forma concluyente la selección del retrato ni su tabla/paquete. No afirmo que sea la tabla de iconos del selector: son consumidores distintos hasta demostrar lo contrario.

**Pendiente:** seguir la rutina del HUD desde el número de luchador del jugador hasta la lectura del recurso de imagen y su tabla. La ampliación debe incluir ese mapa y sus assets o asignar entradas explícitas para los luchadores añadidos.

## B. Guardado por luchador y personalización

### B.1. Archivo y registros localizados

Se compararon, en modo solo lectura, los dos archivos `BASLUS-21441DBZT2` de 16.384 bytes: el guardado incompleto actual de `saves/Card 1/BASLUS-21441DBZT2` y el guardado completado de `data/complete-save/BASLUS-21441DBZT2`. Difieren en 1.627 bytes. Esta comparación entre dos estados distintos **no es una prueba controlada** y no atribuye por sí sola cada diferencia a una habilidad, objeto o luchador.

| Dato | Offset/tamaño | Estado |
| --- | --- | --- |
| Archivo de guardado | `0x4000` bytes | **MEDIDO** en ambos archivos locales. |
| Tabla de Z-Items | desde `0x1F30`, 4 bytes por índice; la lista de inventario recorre `0x243` (579) registros | **MEDIDO** en el plan de cobertura y en la inicialización de `0x243E38`. Flags 1/2 indican poseído/nuevo; el campo siguiente contiene la cantidad. Esto es inventario de Z-Items, no prueba de equipo por luchador. |
| Registro consultado por número de luchador | 4 bytes; `n < 0x62`: `0x25E8 + 4n`; `n >= 0x62`: `0x25E4 + 4n` | **MEDIDO** en los lectores del juego y del overlay. |
| Campo usado para admitir al luchador en la lista | `int16` en el registro +2; debe ser `> 0` | **MEDIDO** en `0x3DC998`, `0x3DDE30`, `0x248708` y comprobadores de transformación. No se ha asignado significado al resto del registro. |
| Índices con registro direccionable | hasta `n = 151`; el registro final termina en `0x2844` | **MEDIDO** por el límite observado del guardado y la aritmética. `n=97` y `n=98` comparten dirección; el 98 es el hueco “Delete Character” documentado por el plan de roster. |
| Datos de equipo/objetos | aparecen otros accesos al guardado, entre ellos `0x1F30 + 4i`, y un patrón `0x1DFC + 0x22i` | **MEDIDO** como aritmética del código; semántica y rango de `i` pendientes. No se asume que el segundo patrón sea una estructura por luchador. |

**MEDIDO:** los números 140–151 sí caen dentro de la zona direccionable por la fórmula de registro; 152 y superiores quedan fuera del tramo documentado y pueden exceder el archivo si se usa la fórmula sin protección. Eso **no significa** que todo el resto del juego soporte esos números: otros lectores, tablas y packs tienen sus propios límites.

### B.2. Lectura de la comparación

El guardado completo es el ubicado en `data/complete-save/BASLUS-21441DBZT2`, tal como indicó el usuario. El guardado de `saves/Card 1` no está completo; se usó solo como comparación de dos estados y no como un “save de control”. En la región `0x25E4`–`0x2844` cambian **234 de 608 bytes** entre ambos. Sin cambios controlados no es posible concluir qué mitad de cada registro corresponde a desbloqueo, niveles o equipamiento.

**Ejecuciones headless:** se usó como fuente correcta el guardado completo `data/complete-save/BASLUS-21441DBZT2`; `saves/Card 1/BASLUS-21441DBZT2` es solo el guardado incompleto comparado arriba. Una primera ejecución Release con `BT2_START_SCREEN=53`, 5.000 flips y pad vacío acabó en `blocked at checked runtime boundary`, `game_booted=false`, PC `0x311908`, por lo que no alcanzó el menú. Después, `screen_run.py` completó 15.000 flips en modo 53: 1.022 funciones entraron, cero interpretadas, sin llegar a una batalla. `menu_explorer.py` ejecutó 24 rutas más: 1.014 funciones distintas, cero paradas y cero interpretadas. Sus funciones registradas alcanzan `0x3DC5E0`, pero no `0x3DC998`, `0x3DCAe0`, `0x3DE7C0` ni `0x3DF8C8`; por tanto esos probes **no verifican visual ni dinámicamente** las dos listas objetivo. Tampoco se observó escritura del guardado. La comparación de archivos no es una prueba controlada de personalización.

Por tanto, **la ubicación de las habilidades y objetos equipados por luchador sigue sin decidirse**. La comparación existente sirve para orientar una futura prueba, no para certificar el layout. El guardado de `saves/Card 1` es incompleto y no se trata como referencia completa.

### B.3. ¿Hay espacio para luchadores futuros?

- **MEDIDO:** `n=140..151` tiene direcciones de registro dentro del archivo de 16 KiB, aunque el código de carga de luchadores trata los números `>=140` mediante otra fórmula. Guardado y recursos del personaje son límites distintos.
- **MEDIDO:** `n>=152` no tiene registro dentro del rango de 152 índices utilizado por la documentación del proyecto; cualquier acceso indexado necesita extenderse o protegerse.
- **SUPUESTO:** reservar una extensión por luchador en un archivo lateral versionado, asociado al guardado/card, evitaría desplazar los datos existentes. Si se requiere que el dato viaje en una tarjeta PS2, la alternativa es ampliar el formato de guardado; eso puede romper compatibilidad con el juego original y no está recomendado sin una decisión explícita.
- **Puntos candidatos de lectura/escritura:** las rutinas generales que cargan y guardan el bloque de `0x4000` bytes (lectura/escritura observada alrededor de `0x00288F60`, `0x0028A6D8` y el buffer global `0x00387F2C`) y cada lector/escritor específico hallado después. Estos son candidatos de investigación, no hooks confirmados para añadir campos.

### B.4. Relación con la batalla

**MEDIDO:** el cargador de batalla lee la parte 17 del paquete de traje para objetivos de transformación (bytes 0–3) y la identidad del luchador (byte 61), y usa `progress_chara_param.dat` (entrada 2170; bytes 12–15 del registro para formas) para las formas, según el [plan de roster](ROSTER_PLAN.md). El chequeo de desbloqueo consulta el registro de guardado del luchador destino. Por eso un número >=152 necesitaría como mínimo un mecanismo válido para resolver los registros de luchador y destino de transformación.

**No demostrado:** que los valores de Evolution Z/Custom encontrados en otros sectores del guardado cambien el coste de Ki o la lógica de transformación. Los destinos de transformación de la parte 17 y las formas del registro de `progress_chara_param.dat` afectan la transformación de batalla por separado; no se debe inferir que el registro de guardado de 4 bytes contenga esos valores ni el coste de Ki.

## Funciones y huellas

| Imagen | SHA-256 local | Uso de las direcciones citadas |
| --- | --- | --- |
| `rom/DBZP.BIN` | `04D36D81B0D9BC9E7F8D66ACAC243CCAEC9747CDA88D27E456E5047E89F4D065` | Overlay; direcciones `0x3DC998`, `0x3DCAe0`, `0x3DD160`, `0x3DDE30`, `0x3DE7C0`, `0x3DEC38`, `0x3DF8C8`, `0x3DF9E8`. |
| `rom/SLUS_214.41` | `906A1E50D973C2EACCE384CBC0DB7E38C599311E4F872051D0E4C25708F6C501` | Ejecutable principal; referencias a lectura de registro/listado y servicios de guardado. |

Las huellas identifican los archivos locales usados; no son hash por función. Las direcciones son las direcciones virtuales del decompilado Ghidra. No se calculó un hash de bytes por función. Los puntos de lectura/escritura de guardado listados requieren confirmar su caller, buffer y formato antes de ser hookeados.

## Orden propuesto para implementar después del análisis

1. Localizar y nombrar con evidencia las pantallas `0x2C` y `0x2D`; identificar sus recursos AFS y tablas exactas.
2. Registrar el formato/longitud de la lista y los arrays de dibujo, navegación y selección en ambas pantallas.
3. Identificar con una prueba controlada de un único luchador/objeto las direcciones de guardado que contienen equipamiento; repetir con una copia descartable del guardado completo y verificar el diff.
4. Mapear el retrato del HUD desde el estado del jugador hasta la entrada de recurso usada.
5. Diseñar extensión versionada con compatibilidad de guardados existentes; no elegir entre archivo lateral y guardado ampliado hasta conocer el contrato del jugador/PCSX2.
6. Solo entonces implementar la lista y datos para 134–151, y después números >=152 con validación de cada límite, transformación y retrato.
7. Probar pantallas, guardar/cargar, transformaciones, seleccionar y luchar; comprobar que un guardado sin extensión se comporta como antes.

## Pendiente de decidir

- Qué rama (`0x2C` o `0x2D`) corresponde nominalmente a Evolution Z y cuál a Custom.
- Qué recurso exacto contiene cada lista, icono, nombre e imagen de pantalla.
- El significado completo de los 4 bytes del registro por luchador y si existen otros registros per-character que tengan equipamiento.
- El layout de habilidades personalizadas/objetos equipados y sus lectores/escritores.
- El lector del retrato de batalla y su índice/paquete.
- Si se desea que los datos de números >=152 estén en un sidecar del port o en un formato extendido de tarjeta.
- Los hashes por función de máquina: solo se calcularon hashes de los dos archivos ejecutables locales.
