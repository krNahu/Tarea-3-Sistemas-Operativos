#ifndef SIMULATOR_HPP
#define SIMULATOR_HPP

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <random>
#include <string>
#include <vector>

using namespace std;

enum class Mecanismo { CONTIGUA = 1, ENLAZADA = 2, INDEXADA = 3 };

struct Config {
    long long disco_MB = 0;
    long long bloque_KB = 0;
    Mecanismo mecanismo = Mecanismo::CONTIGUA;
    long long min_KB = 0;
    long long max_KB = 0;
    double escala_tiempo = 1.0;
};

enum class TipoBloque { LIBRE, DATOS, INDICE };

struct Bloque {
    TipoBloque tipo = TipoBloque::LIBRE;
    int id_archivo = -1;
    int siguiente = -1;
};

struct Archivo {
    int id = 0;
    string nombre;
    long long tam_bytes = 0;
    int primer_bloque = -1;
    long long longitud = 0;
    vector<int> bloques;
    vector<int> bloques_indice;
};

struct InfoHuecos {
    long long libres = 0;
    long long huecos = 0;
    long long mayor = 0;
    double fragmentacion = 0.0;
};

enum class MotivoTermino { NINGUNO, SIN_ESPACIO, FRAGMENTACION };

class Simulator {
public:
    explicit Simulator(const Config& cfg);

    void ejecutar();

private:
    static constexpr long long TAM_PUNTERO = 4;

    struct Necesidad {
        long long datos;
        long long indice;
    };

    Config cfg_;
    mt19937 rng_;
    long long bytes_bloque_ = 0;
    long long total_bloques_ = 0;
    long long bloques_libres_ = 0;
    vector<Bloque> bloques_;
    vector<Archivo> activos_;
    int contador_ids_ = 0;

    long long creados_ = 0;
    long long eliminados_ = 0;
    long long accesos_total_ = 0;
    long long lecturas_ = 0;
    double frag_suma_ = 0.0;
    long long frag_muestras_ = 0;

    MotivoTermino motivo_ = MotivoTermino::NINGUNO;
    string fallo_nombre_;
    long long fallo_tam_bytes_ = 0;
    long long fallo_datos_ = 0;
    long long fallo_indice_ = 0;
    long long fallo_libres_ = 0;
    InfoHuecos fallo_huecos_;

    mutex mtx_;
    condition_variable cv_;
    bool detener_ = false;
    chrono::steady_clock::time_point inicio_;

    void bucle_periodico(long long t_inicio, long long periodo, void (Simulator::*evento)(long long));
    chrono::steady_clock::time_point instante(long long t_sim) const;

    void evento_crear(long long t);
    void evento_eliminar(long long t);
    void evento_acceso(long long t);

    Necesidad calcular_necesidad(long long tam_bytes) const;
    long long punteros_por_bloque() const;
    int buscar_first_fit(long long n) const;
    vector<int> tomar_libres(long long n) const;
    void asignar(Archivo& a, const Necesidad& nec, int inicio_contiguo);
    void liberar(const Archivo& a);

    InfoHuecos medir_fragmentacion() const;
    void registrar_fragmentacion();
    void terminar(long long t, MotivoTermino motivo, const Archivo& a, const Necesidad& nec);
    void imprimir_configuracion() const;
    void imprimir_estadisticas() const;
};

#endif
