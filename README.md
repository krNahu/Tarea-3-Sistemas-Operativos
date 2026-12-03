# Tarea 3 – Simulador de asignación de archivos (Sistemas Operativos)

Simulador en **C++17** (Linux/UNIX) de gestión de almacenamiento secundario con tres mecanismos de asignación: contigua (First-Fit), enlazada e indexada (índices encadenados).

* **Integrantes:** Jessica Aguilera, Cristóbal Araya
* **Video de demostración:** https://drive.google.com/drive/folders/1Rs7VT791mhSNNjcqL8DfTqJTt2wJRsk1?usp=drive_link
* **Entorno de desarrollo:** Ubuntu 24.04 (máquina virtual en VMware), g++ 13.3.0

* ## Archivos utilizados

| Archivo         | Contenido                                                              |
|-----------------|------------------------------------------------------------------------|
| `main.cpp`      | Lee y valida los parámetros por consola y lanza el simulador.          |
| `Simulator.hpp` | Estructuras (`Bloque`, `Archivo`, `Config`) y la clase `Simulator`.    |
| `Simulator.cpp` | Asignación, eventos periódicos, hilos, fragmentación y estadísticas.   |

## Compilación y ejecución

Compilación estricta, como pide la rúbrica:

```bash
g++ -Wall -Wextra -std=c++17 main.cpp Simulator.cpp -o simulador -lpthread
./simulador
```
El programa pide por consola, validando cada dato (si es inválido o está fuera de rango, lo vuelve a pedir):

1. Tamaño del disco (MB).
2. Tamaño de bloque (KB).
3. Mecanismo: `1` Contigua, `2` Enlazada, `3` Indexada.
4. Tamaño mínimo y máximo de los archivos generados (KB).

Parámetros usados en el video: disco 2 MB, bloque 4 KB, archivos entre 10 y 80 KB, probando los tres mecanismos (`1`, `2` y `3`).

**Opcional (solo para pruebas):** `./simulador --escala 20` acelera el reloj 20 veces. Sin el argumento corre en tiempo real.

## Cómo funciona

El disco se divide en `total_bloques = (disco_MB * 1024) / bloque_KB` bloques. Un puntero mide **4 bytes**.

* **Creación (cada 2 s desde t = 0):** se genera un archivo con ID único y tamaño aleatorio en `[min, max]` KB.
* **Desde t = 30 s, cada 5 s:** se **elimina** un archivo aleatorio y se simula el **acceso** a una posición
  lógica (en bytes) de otro archivo aleatorio, mostrando bloque lógico, bloque físico y accesos a disco.
* Tras cada creación o eliminación se registra la **fragmentación externa**.
* **Término:** al intentar crear un archivo y no haber bloques libres suficientes (o, en contigua, no haber un
  hueco contiguo suficiente). Se detienen los hilos y se imprimen las estadísticas.

### Estructuras de datos

* `vector<Bloque> bloques_`: tabla de bloques. Cada `Bloque` guarda su tipo (`LIBRE`, `DATOS`, `INDICE`),
  el ID del archivo dueño y `siguiente` (enlace de la cadena en enlazada, o de índice a índice en indexada).
* `vector<Archivo> activos_`: un registro por archivo activo (hace de FCB): tamaño, bloque inicial/primero,
  longitud (contigua), lista de bloques de datos en orden lógico y lista de bloques índice.

  ### Cálculo de bloques por mecanismo

Sea `B = bloque_KB * 1024` bytes y `P = B / 4` punteros por bloque.

| Mecanismo | Bloques que usa un archivo de `T` bytes |
|-----------|-----------------------------------------|
| Contigua  | `ceil(T / B)` consecutivos (First-Fit). |
| Enlazada  | `ceil(T / (B - 4))`, en cualquier bloque libre; el último apunta a `-1`. |
| Indexada  | `n = ceil(T / B)` de datos + `K` bloques índice. Si `n <= P`, `K = 1`. Si no, cada índice (salvo el último) usa un puntero para encadenar al siguiente, así que `K = ceil((n - P) / (P - 1)) + 1`. |

### Accesos a disco por lectura (el directorio/FCB ya está en memoria)

Para la posición `pos`, el bloque lógico es `lb = pos / B` (en enlazada, `pos / (B - 4)`).

* **Contigua:** 1 acceso. Bloque físico = `inicio + lb`.
* **Enlazada:** `lb + 1` accesos; se recorre realmente la cadena de `siguiente`.
* **Indexada:** el dato `lb` está en el índice `j = min(lb / (P-1), K-1)`. Accesos = `(j + 1)` índices leídos
  + 1 bloque de datos. Con un solo índice son 2 accesos.

### Fragmentación externa

`frag = 1 - (mayor hueco libre contiguo / bloques libres totales)`, en porcentaje (0 si no hay bloques libres),
junto con la cantidad de huecos libres. El promedio final se calcula sobre las mediciones tomadas después de cada
creación y eliminación.

Solo en la asignación **contigua** la fragmentación impide asignar un archivo. En enlazada e indexada se mide igual,
pero cualquier bloque libre sirve, por lo que esas simulaciones terminan por falta de espacio total.

### Concurrencia

Hay **tres hilos** (`std::thread`): creación, eliminación y acceso. Un único `std::mutex` protege la tabla de
bloques, los archivos activos, las estadísticas, el generador aleatorio y la salida por consola; así cada evento
es atómico y las líneas del log no se mezclan. Cada hilo duerme con `condition_variable::wait_until` hasta su
próximo instante, y al terminar la simulación se pone `detener_ = true` y se hace `notify_all()`, de modo que los
hilos despiertan de inmediato y el programa los une con `join()` antes de imprimir las estadísticas.

Como cada evento corre en su propio hilo, los eventos que caen en el mismo segundo (por ejemplo, en t = 30 s)
pueden aparecer en distinto orden de una ejecución a otra.

## Estadísticas finales

Motivo exacto de término y tamaño del archivo que no cupo; utilización del disco; archivos creados, eliminados y
activos; fragmentación externa final y promedio; y promedio de accesos a disco por lectura simulada.

## Resultados de ejemplo

Ejecuciones con disco de 2 MB (512 bloques de 4 KB) y archivos de 10 a 80 KB. Los valores cambian en cada
ejecución porque los tamaños y las elecciones son aleatorias, pero la tendencia se mantiene.

| | Contigua | Enlazada | Indexada |
|---|---|---|---|
| Motivo de término | Fragmentación externa | Falta de espacio total | Falta de espacio total |
| Utilización del disco | 92,38 % | 97,85 % | 97,85 % |
| Fragmentación externa final | 69,23 % | 0,00 % | 9,09 % |
| Promedio de accesos por lectura | 1,00 | 6,17 | 2,00 |

## Notas

* El archivo que provoca el término no cuenta como "creado".
* Si la simulación termina antes de t = 30 s (disco muy pequeño), no hay lecturas y el promedio de accesos se
  informa como "sin datos".
