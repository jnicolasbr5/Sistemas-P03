// Universidad de La Laguna
// Escuela Superior de Ingeniería y Tecnología
// Grado en Ingeniería Informática
// Asignatura: Sistemas Operativos  
// Curso: 2º
// Práctica 2: Comunicación entre procesos
// Autor: Juan Nicolás Becerra Rogatinscaia
// Correo: alu0101743011@ull.edu.es
// Fecha: 01/11/2025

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

#include "files.h"

std::atomic<bool> quit_requested{false};

// MODIFICACION
std::atomic<bool> cancel_copy{false};

// Copiar archivos
std::expected<void, std::system_error> copy_file(const std::string& src_path, const std::string& dest_path, mode_t dst_perms=0) {
	const char* srcpath = src_path.c_str();
	const char* destpath = dest_path.c_str();

  // MODIFICACION

	// Abrir archivo de ORIGEN
	int fd_origen = open(srcpath, O_RDONLY);
	if (fd_origen == -1) {
		return std::unexpected(std::system_error(errno, std::system_category(), "Error al abrir el archivo de ORIGEN"));
	}

	std::string ruta_destino;
	struct stat info_destino;

	// Si la ruta de DESTINO existe
	if (stat(destpath, &info_destino) == 0) {

		// Si DESTINO ya existe y es un directorio, el programa debe copiar ORIGEN dentro de ese  directorio.
		if (S_ISDIR(info_destino.st_mode)) {
			ruta_destino = dest_path + "/" + get_filename(src_path);
			destpath = ruta_destino.c_str();
		}
	}

	// Sobreescribe el archivo de destino y/o creándolo
	int fd_destino = open(destpath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (fd_destino == -1) {
			return std::unexpected(std::system_error(errno, std::system_category(), "Error al abrir el archivo de DESTINO"));
	} 

	// Buffer con tamaño fijo 16KB (65536 bytes)
	size_t size = 65536;
	std::vector<uint8_t> buffer;
	buffer.resize(size);

	// Lectura
	ssize_t bytes_read;
	ssize_t total_read = 0;
	
	while (total_read < size) {
    // MODIFICACION
    if (!cancel_copy) {
		  bytes_read = read(fd_origen, buffer.data() + total_read, size - total_read);
		  if (bytes_read == -1) {
			  return std::unexpected(std::system_error(errno, std::system_category(), "Error al leer el archivo de ORIGEN"));
	  	}
		  else if (bytes_read == 0) {
			  break;
		  }
		  total_read += bytes_read;
    }
	}
	buffer.resize(total_read);
	
	// Escritura
	ssize_t bytes_written;
	ssize_t total_written = 0;

	while (total_written < buffer.size()) {

    // MODIFICACION
    if (!cancel_copy) {
		  bytes_written = write(fd_destino, buffer.data() + total_written, buffer.size() - total_written);
		  if (bytes_written == -1) {
			  return std::unexpected(std::system_error(errno, std::system_category(), "Error al escribir en el archivo de DESTINO"));
		  }
		  total_written += bytes_written;
	  }
  }
	close(fd_origen);
	close(fd_destino);
	return {};
}

std::expected<pid_t, std::system_error> read_server_pid(const std::string& pid_file_path) {
  if (!file_exists(pid_file_path)) {
    return std::unexpected(std::system_error(errno, std::system_category(), "ERROR: No existe el archivo del servidor"));
  }
  char buffer[64];
  int fd = open(pid_file_path.c_str(), O_RDONLY);
  if (fd == -1) {
    return std::unexpected(std::system_error(errno, std::system_category(), "Error al abrir el archivo que contiene el pid"));
  }
  ssize_t num_bytes = read(fd, buffer, sizeof(buffer));
  close(fd);
  if (num_bytes == -1) {
    return std::unexpected(std::system_error(errno, std::system_category(), "Error al leer el archivo que contiene el pid"));
  } else {
    pid_t pid = atoi(buffer);
    return pid;
  }
}

bool is_server_running(pid_t pid) {
  if (kill(pid, 0) == -1) {
    if(errno == ESRCH) {
      std::println(stdout, "El proceso no existe.");
      return false;
    }
  } else {
    return true;
  }
  return false;
}

std::expected<void, std::system_error> create_fifo(const std::string& fifo_path) {
  // Elimino la FIFO con unlink
  if (file_exists(fifo_path)) {
    int result = unlink(fifo_path.c_str());
    if (result == -1) {
      return std::unexpected(std::system_error(errno, std::system_category(), "ERROR: No se pudo eliminar el FIFO anterior"));
    }
  }

  // Creo la FIFO con unlink
  int fd_fifo = mkfifo(fifo_path.c_str(), 0666);
  if (fd_fifo == -1) {
    return std::unexpected(std::system_error(errno, std::system_category(), "ERROR: No se pudo crear la FIFO"));
  }
  return {};
}

std::expected<void, std::system_error> write_pid_file(const std::string& pid_file_path) {
  pid_t pid_server = getpid();
  int fd = open(pid_file_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd == -1) {
    return std::unexpected(std::system_error(errno, std::system_category(), "Error al abrir el archivo backup-server.pid"));
  }
  std::string pid_str = std::to_string(pid_server) + "\n";
  ssize_t num_bytes = write(fd, pid_str.c_str(), pid_str.size());
  close(fd);
  if (num_bytes == -1) {
    return std::unexpected(std::system_error(errno, std::system_category(), "Error al escribir en el archivo backup-server.pid"));
  }
  return {};
}

void signal_handler(int signum) {
  switch (signum) {
  case SIGTERM:
    write(STDOUT_FILENO, "Recibida señal SIGTERM\n", 24); 
    break;
  case SIGINT:
    write(STDOUT_FILENO, "Señal de terminación recibida, cerrando...\n", 45);
    quit_requested = true;
    break;

    // MODIFICACIÓN
  case SIGUSR1: 
    write(STDOUT_FILENO, "Cancelando la copia...\n", 24);
    cancel_copy = true;
    break;

  default:
    write(STDOUT_FILENO, "Recibida señal desconocida\n", 29);
    break;
  }
}

std::expected<void, std::system_error> setup_signal_handler() {
  // Manejo síncrono
  sigset_t signal_set;
  int signal = sigemptyset(&signal_set);
  if (signal == -1) {
    std::println(stderr, "Error al enviar señales ");
    return std::unexpected(std::system_error(errno, std::system_category(), "Error al enviar señales."));
  }
  signal = sigaddset(&signal_set, SIGUSR1);
  if (signal == -1) {
    return std::unexpected(std::system_error(errno, std::system_category(), "Error al añadir la señal SIGUSR1 al conjunto."));
  }
  signal = sigprocmask(SIG_BLOCK, &signal_set, NULL);
  if (signal == -1) {
    return std::unexpected(std::system_error(errno, std::system_category(), "Error al bloquear señales."));
  }

  // Manejo asincronico
  struct sigaction sa{};
  sa.sa_handler = signal_handler;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = 0;
  if (sigaction(SIGTERM, &sa, NULL) == -1) {
    return std::unexpected(std::system_error(errno, std::system_category(), "Error al configurar el manejador"));
  }
  if (sigaction(SIGINT, &sa, NULL) == -1) {
    return std::unexpected(std::system_error(errno, std::system_category(), "Error al configurar el manejador"));
  }

  return {};
}

std::expected<std::string, std::system_error> read_path_from_fifo(int fifo_fd) {
  char buffer[PATH_MAX];
  std::string ruta;
  ssize_t num_bytes = read(fifo_fd, buffer, PATH_MAX);
  while (num_bytes < PATH_MAX) {
    if (num_bytes < 0) {
        return std::unexpected(std::system_error(errno, std::system_category(), "Error al leer la FIFO."));
    }
    if (num_bytes == 0) {
      break;
    }
    for (size_t i = 0; i < num_bytes; i++) {
      if (buffer[i] == '\n') {
        return ruta;
      }
      ruta += buffer[i];
    }
  }
  return ruta;
}

void run_server(int fifo_fd, const std::string& backup_dir) {
  sigset_t signal_set;
  siginfo_t out_info;
  int signal = sigemptyset(&signal_set);
  if (signal == -1) {
    std::println(stderr, "Error al crear el conjunto de señales.");
    return;
  }
  signal = sigaddset(&signal_set, SIGUSR1);
  if (signal == -1) {
    std::println(stderr, "Error al añadir la señal SIGUSR1 al conjunto.");
    return;
  }
  while (!quit_requested) {
    sigwaitinfo(&signal_set, &out_info);
    auto fifo_lectura = read_path_from_fifo(fifo_fd);
    if (!fifo_lectura.has_value()) {
      std::println(stderr, "ERROR: no se pudo leer la ruta de la FIFO.");
      return;
    } 
    std::string ruta_origen = fifo_lectura.value();
    std::string nombre_archivo = get_filename(ruta_origen);
    std::string ruta_destino = backup_dir + "/" + nombre_archivo;
    auto resultado = copy_file(ruta_origen, ruta_destino);
    if (!resultado.has_value()) {
      std::println("error al hacer backup de {}: {}", ruta_origen, resultado.error().what());
      return;
    } 
    // MODIFICACION
    else if (cancel_copy) {
      std::println("backup fue cancelado: {} -> {}", ruta_origen, ruta_destino);
    }

    else {
      std::println("backup completado: {} -> {}", ruta_origen, ruta_destino);
    }
  }
  return;
}

int main(int argc, char* argv[]) {
  if (argc > 2) {
    std::println(stderr, "ERROR: Número de argumentos inválido");
    return EXIT_FAILURE;
  } 
  std::string directorio_destino;
  std::filesystem::path cwd = std::filesystem::current_path();

  std::string directorio_trabajo = get_work_dir_path();
  if (directorio_trabajo.empty()) {
    std::println("ERROR: la variable de entorno no existe.");
    return EXIT_FAILURE;
  }

  // Si se pasa una ruta como argumento
  if (argc == 2) {
    directorio_destino = std::string(argv[1]);
  } else { // Si no, se utilizará el directorio actual de trabajo
    directorio_destino = cwd.string();
  }

  
  // Verifica que el directorio de destino existe y es accesible
  if(!file_exists(directorio_destino)) {
    std::println(stderr, "ERROR: El directorio de destino no existe.");
    return EXIT_FAILURE;
  }
  if(!is_directory(directorio_destino)) {
    std::println(stderr, "ERROR: La ruta de destino no es un directorio");
    return EXIT_FAILURE;
  }

  // Comprueba que no haya otro servidor ejecutandose
  std::string ruta_servidor = directorio_trabajo + "/backup-server.pid";
  auto servidor = read_server_pid(ruta_servidor);
  if (!servidor.has_value()) {
    std::println(stderr, "Error ({}): {}", servidor.error().code().value(),
								servidor.error().what());
    return EXIT_FAILURE;
  }
  pid_t pid_servidor = servidor.value();
  if (is_server_running(pid_servidor)) { // Si hay un servidor ejecutandose
    std::println(stderr, "ERROR: Otro servidor está ejecutándose.");
    return EXIT_FAILURE;
  } else { 
    std::println(stdout, "Advertencia: El archivo tiene un pid de un servidor anterior");
    unlink(ruta_servidor.c_str());
  }

  // 4) Crea la tubería con nombre FIFO
  std::string ruta_fifo = directorio_trabajo + "/backup.fifo";
  auto fifo = create_fifo(ruta_fifo);
  if (!fifo.has_value()) {
    std::println(stderr, "Error ({}): {}", fifo.error().code().value(),
								fifo.error().what());
    return EXIT_FAILURE;
  }

  // 5) Escribe su PID en el archivo backup-server.pid.
  auto archivo = write_pid_file(ruta_servidor);
  if (!archivo.has_value()) {
    std::println(stderr, "Error ({}): {}", servidor.error().code().value(),
								servidor.error().what());
    return EXIT_FAILURE;
  }

  // 6) Configura el manejo de señales para bloquear SIGUSR1.
  auto manejo_señales = setup_signal_handler();
  if (!manejo_señales.has_value()) {
    std::println(stderr, "Error ({}): {}", manejo_señales.error().code().value(),
								manejo_señales.error().what());
    return EXIT_FAILURE;
  }

  // 7) Abre la FIFO para lectura.
  int fd_fifo = open(ruta_fifo.c_str(), O_RDONLY);
  if (fd_fifo == -1) {
    std::println(stderr, "Error al configurar el manejador");
    return EXIT_FAILURE;
  }

  // 8) Muestra un mensaje indicando que está listo
  std::println("{}: esperando solicitudes de backup en {}", std::string(argv[0]), directorio_destino);

  // 9) Entra en un bucle infinito esperando señales.
  run_server(fd_fifo, directorio_destino);
  return EXIT_SUCCESS;
}