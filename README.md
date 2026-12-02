# Tarea 3 – Simulador de asignación de archivos (Sistemas Operativos)

Simulador en **C++17** (Linux/UNIX) de gestión de almacenamiento secundario con tres mecanismos de asignación: contigua (First-Fit), enlazada e indexada (índices encadenados).

* **Integrantes:** Jessica Aguilera, Cristóbal Araya
* **Video de demostración:** se está editando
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
