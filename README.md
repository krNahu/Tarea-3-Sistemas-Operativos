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
