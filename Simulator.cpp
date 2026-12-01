#include "Simulator.hpp"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <thread>

using namespace std;

namespace {
long long techo(long long a, long long b) { return (a + b - 1) / b; }

string formatear_bloques(vector<int> v, size_t max_tramos = 12) {
    sort(v.begin(), v.end());
    vector<string> tramos;
    for (size_t i = 0; i < v.size();) {
        size_t j = i;
        while (j + 1 < v.size() && v[j + 1] == v[j] + 1) ++j;
        tramos.push_back(j == i ? to_string(v[i]) : to_string(v[i]) + "-" + to_string(v[j]));
        i = j + 1;
    }
    ostringstream os;
    os << "[";
    for (size_t k = 0; k < tramos.size() && k < max_tramos; ++k) {
        if (k > 0) os << ", ";
        os << tramos[k];
    }
    if (tramos.size() > max_tramos) os << ", ... (+" << (tramos.size() - max_tramos) << " tramos)";
    os << "]";
    return os.str();
}

string marca(long long t) { return "[t = " + to_string(t) + "s]"; }

const char* nombre_mecanismo(Mecanismo m) {
    switch (m) {
        case Mecanismo::CONTIGUA: return "Contigua (First-Fit)";
        case Mecanismo::ENLAZADA: return "Enlazada";
        case Mecanismo::INDEXADA: return "Indexada (índices encadenados)";
    }
    return "?";
}
}

Simulator::Simulator(const Config& cfg) : cfg_(cfg), rng_(random_device{}()) {
    bytes_bloque_ = cfg_.bloque_KB * 1024;
    total_bloques_ = (cfg_.disco_MB * 1024) / cfg_.bloque_KB;
    bloques_.assign(static_cast<size_t>(total_bloques_), Bloque{});
    bloques_libres_ = total_bloques_;
}

chrono::steady_clock::time_point Simulator::instante(long long t_sim) const {
    chrono::duration<double> d(static_cast<double>(t_sim) / cfg_.escala_tiempo);
    return inicio_ + chrono::duration_cast<chrono::steady_clock::duration>(d);
}

void Simulator::bucle_periodico(long long t_inicio, long long periodo, void (Simulator::*evento)(long long)) {
    unique_lock<mutex> lock(mtx_);
    for (long long t = t_inicio; !detener_; t += periodo) {
        if (cv_.wait_until(lock, instante(t), [this] { return detener_; })) break;
        (this->*evento)(t);
    }
}

void Simulator::ejecutar() {
    imprimir_configuracion();
    inicio_ = chrono::steady_clock::now();
    cout << fixed << setprecision(2);

    thread hilo_crear(&Simulator::bucle_periodico, this, 0, 2, &Simulator::evento_crear);
    thread hilo_eliminar(&Simulator::bucle_periodico, this, 30, 5, &Simulator::evento_eliminar);
    thread hilo_acceso(&Simulator::bucle_periodico, this, 30, 5, &Simulator::evento_acceso);

    {
        unique_lock<mutex> lock(mtx_);
        cv_.wait(lock, [this] { return detener_; });
    }

    hilo_crear.join();
    hilo_eliminar.join();
    hilo_acceso.join();

    imprimir_estadisticas();
}

long long Simulator::punteros_por_bloque() const { return bytes_bloque_ / TAM_PUNTERO; }

Simulator::Necesidad Simulator::calcular_necesidad(long long tam_bytes) const {
    Necesidad n{0, 0};
    switch (cfg_.mecanismo) {
        case Mecanismo::CONTIGUA:
            n.datos = techo(tam_bytes, bytes_bloque_);
            break;
        case Mecanismo::ENLAZADA:

            n.datos = techo(tam_bytes, bytes_bloque_ - TAM_PUNTERO);
            break;
        case Mecanismo::INDEXADA: {
            n.datos = techo(tam_bytes, bytes_bloque_);
            const long long P = punteros_por_bloque();
            if (n.datos <= P) {
                n.indice = 1;
            } else {
                n.indice = techo(n.datos - P, P - 1) + 1;
            }
            break;
        }
    }
    return n;
}

int Simulator::buscar_first_fit(long long n) const {
    long long corrida = 0;
    for (long long i = 0; i < total_bloques_; ++i) {
        if (bloques_[i].tipo == TipoBloque::LIBRE) {
            if (++corrida == n) return static_cast<int>(i - n + 1);
        } else {
            corrida = 0;
        }
    }
    return -1;
}

vector<int> Simulator::tomar_libres(long long n) const {
    vector<int> libres;
    libres.reserve(static_cast<size_t>(n));
    for (long long i = 0; i < total_bloques_ && static_cast<long long>(libres.size()) < n; ++i) {
        if (bloques_[i].tipo == TipoBloque::LIBRE) libres.push_back(static_cast<int>(i));
    }
    return libres;
}

void Simulator::asignar(Archivo& a, const Necesidad& nec, int inicio_contiguo) {
    auto ocupar = [this, &a](int b, TipoBloque tipo, int siguiente) {
        bloques_[b].tipo = tipo;
        bloques_[b].id_archivo = a.id;
        bloques_[b].siguiente = siguiente;
        --bloques_libres_;
    };

    switch (cfg_.mecanismo) {
        case Mecanismo::CONTIGUA:
            a.primer_bloque = inicio_contiguo;
            a.longitud = nec.datos;
            for (long long i = 0; i < nec.datos; ++i) {
                const int b = inicio_contiguo + static_cast<int>(i);
                ocupar(b, TipoBloque::DATOS, -1);
                a.bloques.push_back(b);
            }
            break;

        case Mecanismo::ENLAZADA: {
            a.bloques = tomar_libres(nec.datos);
            for (size_t i = 0; i < a.bloques.size(); ++i) {
                const int sig = (i + 1 < a.bloques.size()) ? a.bloques[i + 1] : -1;
                ocupar(a.bloques[i], TipoBloque::DATOS, sig);
            }
            a.primer_bloque = a.bloques.front();
            break;
        }

        case Mecanismo::INDEXADA: {
            vector<int> libres = tomar_libres(nec.indice + nec.datos);
            a.bloques_indice.assign(libres.begin(), libres.begin() + nec.indice);
            a.bloques.assign(libres.begin() + nec.indice, libres.end());
            for (size_t j = 0; j < a.bloques_indice.size(); ++j) {
                const int sig = (j + 1 < a.bloques_indice.size()) ? a.bloques_indice[j + 1] : -1;
                ocupar(a.bloques_indice[j], TipoBloque::INDICE, sig);
            }
            for (int b : a.bloques) ocupar(b, TipoBloque::DATOS, -1);
            a.primer_bloque = a.bloques_indice.front();
            break;
        }
    }
}

void Simulator::liberar(const Archivo& a) {
    for (int b : a.bloques) {
        bloques_[b] = Bloque{};
        ++bloques_libres_;
    }
    for (int b : a.bloques_indice) {
        bloques_[b] = Bloque{};
        ++bloques_libres_;
    }
}

InfoHuecos Simulator::medir_fragmentacion() const {
    InfoHuecos r;
    long long corrida = 0;
    for (long long i = 0; i <= total_bloques_; ++i) {
        const bool libre = (i < total_bloques_) && bloques_[i].tipo == TipoBloque::LIBRE;
        if (libre) {
            ++corrida;
            ++r.libres;
        } else if (corrida > 0) {
            ++r.huecos;
            r.mayor = max(r.mayor, corrida);
            corrida = 0;
        }
    }
    if (r.libres > 0) r.fragmentacion = 100.0 * (1.0 - static_cast<double>(r.mayor) / static_cast<double>(r.libres));
    return r;
}

void Simulator::registrar_fragmentacion() {
    const InfoHuecos f = medir_fragmentacion();
    frag_suma_ += f.fragmentacion;
    ++frag_muestras_;
    cout << "           Fragmentación externa: " << f.fragmentacion << "% (huecos libres: " << f.huecos
            << ", mayor hueco: " << f.mayor << " bloques, libres: " << f.libres << ")" << endl;
}

void Simulator::evento_crear(long long t) {
    Archivo a;
    a.id = ++contador_ids_;
    a.nombre = "archivo_" + to_string(a.id);
    uniform_int_distribution<long long> dist(cfg_.min_KB, cfg_.max_KB);
    a.tam_bytes = dist(rng_) * 1024;

    const Necesidad nec = calcular_necesidad(a.tam_bytes);
    const long long requeridos = nec.datos + nec.indice;

    if (requeridos > bloques_libres_) {
        terminar(t, MotivoTermino::SIN_ESPACIO, a, nec);
        return;
    }

    int inicio = -1;
    if (cfg_.mecanismo == Mecanismo::CONTIGUA) {
        inicio = buscar_first_fit(requeridos);
        if (inicio < 0) {
            terminar(t, MotivoTermino::FRAGMENTACION, a, nec);
            return;
        }
    }

    asignar(a, nec, inicio);

    cout << marca(t) << " CREAR    " << a.nombre << " (" << a.tam_bytes / 1024 << " KB) -> "
            << nec.datos << " bloques de datos";
    if (nec.indice > 0) cout << " + " << nec.indice << " de índice";
    cout << endl;
    if (cfg_.mecanismo == Mecanismo::CONTIGUA) {
        cout << "           Ubicación: inicio = " << a.primer_bloque << ", longitud = " << a.longitud
                << " -> " << formatear_bloques(a.bloques) << endl;
    } else if (cfg_.mecanismo == Mecanismo::ENLAZADA) {
        cout << "           Cadena de bloques (primero = " << a.primer_bloque << ", último -> -1): "
                << formatear_bloques(a.bloques) << endl;
    } else {
        cout << "           Bloques índice: " << formatear_bloques(a.bloques_indice)
                << " | bloques de datos: " << formatear_bloques(a.bloques) << endl;
    }

    activos_.push_back(a);
    ++creados_;
    registrar_fragmentacion();
}

void Simulator::evento_eliminar(long long t) {
    if (activos_.empty()) {
        cout << marca(t) << " ELIMINAR no hay archivos activos" << endl;
        return;
    }
    uniform_int_distribution<size_t> dist(0, activos_.size() - 1);
    const size_t idx = dist(rng_);
    const Archivo a = activos_[idx];

    liberar(a);
    activos_[idx] = activos_.back();
    activos_.pop_back();
    ++eliminados_;

    vector<int> todos = a.bloques;
    todos.insert(todos.end(), a.bloques_indice.begin(), a.bloques_indice.end());
    cout << marca(t) << " ELIMINAR " << a.nombre << " (" << a.tam_bytes / 1024 << " KB) -> liberados "
            << todos.size() << " bloques: " << formatear_bloques(todos) << endl;
    registrar_fragmentacion();
}

void Simulator::evento_acceso(long long t) {
    if (activos_.empty()) {
        cout << marca(t) << " ACCESO   no hay archivos activos" << endl;
        return;
    }
    uniform_int_distribution<size_t> dist_arch(0, activos_.size() - 1);
    const Archivo& a = activos_[dist_arch(rng_)];
    uniform_int_distribution<long long> dist_pos(0, a.tam_bytes - 1);
    const long long pos = dist_pos(rng_);

    const long long util = (cfg_.mecanismo == Mecanismo::ENLAZADA) ? bytes_bloque_ - TAM_PUNTERO : bytes_bloque_;
    const long long lb = pos / util;

    int fisico = -1;
    long long accesos = 0;
    string detalle;

    switch (cfg_.mecanismo) {
        case Mecanismo::CONTIGUA:

            fisico = a.primer_bloque + static_cast<int>(lb);
            accesos = 1;
            detalle = "cálculo directo (inicio + desplazamiento)";
            break;

        case Mecanismo::ENLAZADA:

            fisico = a.primer_bloque;
            accesos = 1;
            for (long long i = 0; i < lb; ++i) {
                fisico = bloques_[fisico].siguiente;
                ++accesos;
            }
            detalle = "se recorren " + to_string(lb + 1) + " bloques de la cadena";
            break;

        case Mecanismo::INDEXADA: {
            const long long por_indice = punteros_por_bloque() - 1;
            const long long n_indices = static_cast<long long>(a.bloques_indice.size());
            const long long j = min(lb / por_indice, n_indices - 1);
            int indice = a.primer_bloque;
            accesos = 1;
            for (long long i = 0; i < j; ++i) {
                indice = bloques_[indice].siguiente;
                ++accesos;
            }
            fisico = a.bloques[static_cast<size_t>(lb)];
            ++accesos;
            detalle = "bloque índice " + to_string(indice) + " (" + to_string(j + 1) +
                      " índice(s) leído(s)) + 1 bloque de datos";
            break;
        }
    }

    accesos_total_ += accesos;
    ++lecturas_;

    cout << marca(t) << " ACCESO   " << a.nombre << " (" << a.tam_bytes / 1024 << " KB), posición lógica = "
            << pos << " B -> bloque lógico " << lb << endl;
    cout << "           Bloque físico: " << fisico << " | accesos a disco: " << accesos << " | " << detalle
            << endl;
    const InfoHuecos f = medir_fragmentacion();
    cout << "           Fragmentación externa actual: " << f.fragmentacion << "% (huecos libres: " << f.huecos
            << ")" << endl;
}

void Simulator::terminar(long long t, MotivoTermino motivo, const Archivo& a, const Necesidad& nec) {
    motivo_ = motivo;
    fallo_nombre_ = a.nombre;
    fallo_tam_bytes_ = a.tam_bytes;
    fallo_datos_ = nec.datos;
    fallo_indice_ = nec.indice;
    fallo_libres_ = bloques_libres_;
    fallo_huecos_ = medir_fragmentacion();

    cout << marca(t) << " CREAR    " << a.nombre << " (" << a.tam_bytes / 1024 << " KB) -> FALLO: ";
    if (motivo == MotivoTermino::SIN_ESPACIO) {
        cout << "se requieren " << nec.datos + nec.indice << " bloques y solo hay " << fallo_libres_
                << " libres" << endl;
    } else {
        cout << "hay " << fallo_libres_ << " bloques libres pero el mayor hueco contiguo es de "
                << fallo_huecos_.mayor << " (se requieren " << nec.datos << ")" << endl;
    }
    cout << "           Fin de la simulación." << endl;
    detener_ = true;
    cv_.notify_all();
}

void Simulator::imprimir_configuracion() const {
    cout << "=== Simulador de asignación de archivos ===\n"
            << "Mecanismo         : " << nombre_mecanismo(cfg_.mecanismo) << "\n"
            << "Disco             : " << cfg_.disco_MB << " MB\n"
            << "Bloque            : " << cfg_.bloque_KB << " KB (" << bytes_bloque_ << " bytes)\n"
            << "Total de bloques  : " << total_bloques_ << "\n"
            << "Tamaño de archivos: [" << cfg_.min_KB << " KB, " << cfg_.max_KB << " KB]\n"
            << "Tamaño de puntero : " << TAM_PUNTERO << " bytes";
    if (cfg_.mecanismo == Mecanismo::ENLAZADA) {
        cout << " (datos útiles por bloque: " << bytes_bloque_ - TAM_PUNTERO << " bytes)";
    } else if (cfg_.mecanismo == Mecanismo::INDEXADA) {
        cout << " (punteros por bloque índice: " << punteros_por_bloque() << ")";
    }
    cout << "\n-------------------------------------------\n" << endl;
}

void Simulator::imprimir_estadisticas() const {
    const InfoHuecos f = medir_fragmentacion();
    const long long ocupados = total_bloques_ - bloques_libres_;
    const double utilizacion = 100.0 * static_cast<double>(ocupados) / static_cast<double>(total_bloques_);
    const double frag_prom = frag_muestras_ > 0 ? frag_suma_ / static_cast<double>(frag_muestras_) : 0.0;

    cout << "\n=========== ESTADÍSTICAS FINALES ===========\n";
    cout << "1. Motivo de término: ";
    if (motivo_ == MotivoTermino::SIN_ESPACIO) {
        cout << "falta de espacio total en el disco\n";
    } else {
        cout << "fragmentación externa (hay espacio total, pero no un hueco contiguo suficiente)\n";
    }
    cout << "   Archivo que no pudo asignarse: " << fallo_nombre_ << " de " << fallo_tam_bytes_ / 1024
            << " KB (requería " << fallo_datos_ + fallo_indice_ << " bloques: " << fallo_datos_ << " de datos";
    if (fallo_indice_ > 0) cout << " + " << fallo_indice_ << " de índice";
    cout << "; libres: " << fallo_libres_ << ", mayor hueco contiguo: " << fallo_huecos_.mayor << ")\n";

    cout << "2. Utilización del disco: " << ocupados << " / " << total_bloques_ << " bloques ocupados ("
            << utilizacion << "%)\n";
    cout << "3. Archivos creados: " << creados_ << " | eliminados: " << eliminados_
            << " | activos al cierre: " << activos_.size() << "\n";
    cout << "4. Fragmentación externa final: " << f.fragmentacion << "% (huecos libres: " << f.huecos
            << ") | promedio registrado: " << frag_prom << "% (" << frag_muestras_ << " mediciones)\n";
    cout << "5. Promedio de accesos a disco por lectura: ";
    if (lecturas_ > 0) {
        cout << static_cast<double>(accesos_total_) / static_cast<double>(lecturas_) << " (" << lecturas_
                << " lecturas simuladas)\n";
    } else {
        cout << "sin datos (la simulación terminó antes de t = 30s, no hubo lecturas)\n";
    }
    cout << "============================================" << endl;
}
