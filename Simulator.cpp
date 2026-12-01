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
