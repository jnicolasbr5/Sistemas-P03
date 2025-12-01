// Universidad de La Laguna
// Escuela Superior de Ingeniería y Tecnología
// Grado en Ingeniería Informática
// Asignatura: Sistemas Operativos  
// Curso: 2º
// Práctica 2: Comunicación entre procesos
// Autor: Juan Nicolás Becerra Rogatinscaia
// Correo: alu0101743011@ull.edu.es
// Fecha: 01/12/2025

#include <limits.h>

#include "files.h"

// Funciones de backup
bool check_args(int argc) {
  if (argc != 2) return false;
  else return true;
}

std::expected<void, std::system_error> check_work_dir_exists(const std::string& work_dir) {
  if (!file_exists(work_dir)) {
    return std::unexpected(std::system_error(errno, std::system_category(), "ERROR: no existe el directorio de trabajo."));
  }
  if(!is_directory(work_dir)) {
    return std::unexpected(std::system_error(errno, std::system_category(), "ERROR: el directorio de trabajo no es un directorio."));
  }
  return {};
}

std::expected<int, std::system_error> open_fifo_write(const std::string& fifo_path) {
  int fd_fifo = open(fifo_path.c_str(), O_WRONLY);
  if (fd_fifo == -1) {
    return std::unexpected(std::system_error(errno, std::system_category(), "Error al abrir la FIFO."));
  }
  return fd_fifo;
}

std::expected<void, std::system_error> write_path_to_fifo(int fifo_fd, const std::string& file_path) {
  char buffer_fifo[128];
  snprintf(buffer_fifo, sizeof(buffer_fifo), "%s\n", file_path.c_str());
  ssize_t num_bytes = write(fifo_fd, buffer_fifo, sizeof(buffer_fifo));
  if (num_bytes == -1) {
    return std::unexpected(std::system_error(errno, std::system_category(), "Error al escribir en la FIFO"));
  }
  return {};
}

int main(int argc, char* argv[]) {
  if (!check_args(argc)) {
    std::println(stderr, "ERROR: Número de argumentos inválido");
    return EXIT_FAILURE;
  }
  std::filesystem::path cwd = std::filesystem::current_path();

  // 1.- Valida que la variable BACKUP_WORK_DIR esté definida
  std::string variable_entorno = get_work_dir_path();
  if (variable_entorno.empty()) {
    std::println(stderr, "ERROR: La variable de entorno no está definida.");
    return EXIT_FAILURE;
  }
  auto dir_trabajo = check_work_dir_exists(variable_entorno);
  if (!dir_trabajo.has_value()) {
    std::println(stderr, "Error ({}): {}", dir_trabajo.error().code().value(),
								dir_trabajo.error().what());
    return EXIT_FAILURE;
  }

  // 2.- Verifica que el archivo existe y es un archivo regular
  if (!file_exists(std::string(argv[1]))) {
    std::println(stderr, "ERROR: El archivo no existe.");
    return EXIT_FAILURE;
  }
  if (!is_regular_file(std::string(argv[1]))) {
    std::println(stderr, "ERROR: El archivo no es regular.");
    return EXIT_FAILURE;
  }

  // 3. Lee el PID del servidor desde el archivo backup-server.pid.
  std::string ruta_servidor = get_pid_file_path();
  if (!file_exists(ruta_servidor)) {
    std::println(stderr, "ERROR: el archivo backup-server.pid no existe");
    return EXIT_FAILURE;
  }
  int fd_pid = open(ruta_servidor.c_str(), O_RDONLY);
  if (fd_pid == -1) {
    std::println(stderr, "ERROR: no se pudo abrir el archivo del backup-server.pid");
    return EXIT_FAILURE;
  }
  char buffer[32];
  int result = read(fd_pid, buffer, sizeof(buffer));
  if (result == -1) {
    std::println(stderr, "ERROR: no se pudo leer el archivo backup-server.pid");
    return EXIT_FAILURE;
  }
  close(fd_pid);

  // 4. Verifica que el servidor está ejecutándose.
  pid_t pid = std::atoi(buffer);
  if (kill(pid, 0) != 0) {
    if (errno == ESRCH) {
      std::println(stderr, "ERROR: el proceso no existe");
      return EXIT_FAILURE;
    }
  }
  
  // 5. Bloquea la señal SIGPIPE.
  sigset_t signal_set;
  int signal = sigemptyset(&signal_set);
  if (signal == -1) {
    std::println(stderr, "Error al enviar señales ");
    return EXIT_FAILURE;
  }
  signal = sigaddset(&signal_set, SIGPIPE);
  if (signal == -1) {
    std::println(stderr, "Error al añadir la señal SIGPIPE al conjunto");
    return EXIT_FAILURE;
  }
  signal = sigprocmask(SIG_BLOCK, &signal_set, NULL);
  if (signal == -1) {
    std::println(stderr, "Error al bloquear señales");
    return EXIT_FAILURE;
  }

  // 6. Abre la FIFO para escritura.
  std::string ruta_fifo = get_fifo_path();
  auto resultado =  open_fifo_write(ruta_fifo);
  if(!resultado.has_value()) {
    std::println(stderr, "Error ({}): {}", resultado.error().code().value(),
								resultado.error().what());
		return EXIT_FAILURE;
  }
  
  // 7. Convierte la ruta del archivo a ruta absoluta.
  auto absolute_path = get_absolute_path(std::string(argv[1]));
  if (!absolute_path.has_value()) {
    std::println(stderr, "Error ({}): {}", absolute_path.error().code().value(),
								absolute_path.error().what());
    return EXIT_FAILURE;
  }

  // 8. Escribe la ruta en la FIFO.
  auto escritura = write_path_to_fifo(resultado.value(), absolute_path.value());
  if (!escritura.has_value()) {
    std::println(stderr, "Error ({}): {}", resultado.error().code().value(),
								resultado.error().what());
    return EXIT_FAILURE;
  }
  
  // 9. Envía la señal SIGUSR1 al servidor.
  if (kill(pid, SIGUSR1) != 0) {
    std::println(stderr, "ERROR: no se pudo enviar la señal.");
    return EXIT_FAILURE;
  }

  // 10. Cierra la FIFO.
  close(resultado.value());

  // 11. Muestra un mensaje de confirmación.
  std::println("{}: solicitud enviada para {}", std::string(argv[0]), std::string(argv[1]));

  return EXIT_SUCCESS;
}