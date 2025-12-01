#include <atomic>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <filesystem>
#include <iostream>
#include <print>
#include <vector>

#include <fcntl.h>
#include <libgen.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

// Gestión de rutas
std::string get_work_dir_path() {
  char* value = getenv("BACKUP_WORK_DIR");
  if (value) return std::string(value);
  else return std::string();
}

std::string get_fifo_path() {
  std::string fifo_path = get_work_dir_path() + "/backup.fifo";
  return fifo_path;
}

std::string get_pid_file_path() {
  std::string pid_path = get_work_dir_path() + "/backup-server.pid";
  return pid_path;
}

std::expected<std::string, std::system_error> get_absolute_path(const std::string& path) {
  char *absolute_path = realpath(path.c_str(), NULL);
  if (!absolute_path) {
    return std::unexpected(std::system_error(errno, std::system_category(), "ERROR: no se pudo convertir la ruta del archivo a absoluta"));
  }
  std::string ruta = std::string(absolute_path);
  free(absolute_path);
  return ruta;
}

// Utilidades de archivo
bool file_exists(const std::string& path) {
  int acceso =  access(path.c_str(), F_OK);
  if (acceso == -1) {
    return false;
  }
  return true;
}

bool is_regular_file(const std::string& path) {
  struct stat info;
  if (stat(path.c_str(), &info) == 0) {
    if (S_ISREG(info.st_mode)) {
      return true;
    }
  }
  return false;
}

bool is_directory(const std::string& path) {
  struct stat info;
  if (stat(path.c_str(), &info) == 0) {
    if (S_ISDIR(info.st_mode)) {
      return true;
    }
  }
  return false;
}

std::string get_current_dir() {
  return std::filesystem::current_path().string();
}

std::string get_filename(const std::string& path) {
	// Creo un arreglo de caracteres
	char path_char[512];

	// Copio el string en el arreglo
	std::strcpy(path_char, path.c_str());

	// Obtengo unicamente el nombre del archivo
	char* archivo = basename(path_char);
	return std::string(archivo);
}
