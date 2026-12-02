#include <cstdlib>
#include <iostream>
#include <string>

#include "Simulator.hpp"

using namespace std;

namespace {

constexpr long long MAX_BLOQUES = 5000000;

bool leer_entero(const string& mensaje, long long minimo, long long maximo, long long& valor) {
    string linea;
    while (true) {
        cout << mensaje << " [" << minimo << " - " << maximo << "]: " << flush;
        if (!getline(cin, linea)) return false;
        try {
            size_t usados = 0;
            const long long v = stoll(linea, &usados);
            if (usados != linea.find_last_not_of(" \t\r") + 1) throw invalid_argument("basura");
            if (v < minimo || v > maximo) {
                cout << "  Valor fuera de rango. Intente nuevamente.\n";
                continue;
            }
            valor = v;
            return true;
        } catch (const exception&) {
            cout << "  Entrada inválida: ingrese un número entero.\n";
        }
    }
}

}

int main(int argc, char* argv[]) {
    Config cfg;

    if (argc == 3 && string(argv[1]) == "--escala") {
        cfg.escala_tiempo = atof(argv[2]);
        if (cfg.escala_tiempo <= 0.0) {
            cerr << "La escala debe ser un número positivo.\n";
            return 1;
        }
    } else if (argc != 1) {
        cerr << "Uso: " << argv[0] << " [--escala N]\n";
        return 1;
    }

    long long mecanismo = 0;

    if (!leer_entero("Tamaño total del disco en MB", 1, 1048576, cfg.disco_MB)) return 1;

    while (true) {
        if (!leer_entero("Tamaño de cada bloque en KB", 1, cfg.disco_MB * 1024, cfg.bloque_KB)) return 1;
        const long long total = (cfg.disco_MB * 1024) / cfg.bloque_KB;
        if (total <= MAX_BLOQUES) break;
        cout << "  Eso genera " << total << " bloques (máximo " << MAX_BLOQUES
                << "). Use un bloque más grande.\n";
    }

    if (!leer_entero("Mecanismo de asignación (1 = Contigua, 2 = Enlazada, 3 = Indexada)", 1, 3, mecanismo)) return 1;
    cfg.mecanismo = static_cast<Mecanismo>(mecanismo);

    if (!leer_entero("Tamaño mínimo de archivo en KB", 1, 100000000, cfg.min_KB)) return 1;
    if (!leer_entero("Tamaño máximo de archivo en KB", cfg.min_KB, 100000000, cfg.max_KB)) return 1;

    Simulator sim(cfg);
    sim.ejecutar();
    return 0;
}
