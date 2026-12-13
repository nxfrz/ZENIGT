#include <cstdio>
#include <filesystem>
#include "ai/ProjectGenerator.h"

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "Usage : zenigh_project_creator <dossier> <nom du projet>\n");
        return 2;
    }
    if (!zenigh::ProjectGenerator::Generate(std::filesystem::path(argv[1]), argv[2])) {
        std::fprintf(stderr, "Échec de la création du projet.\n");
        return 1;
    }
    std::printf("Projet créé dans %s\n", argv[1]);
    return 0;
}
