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
#include <sstream>
#include <iostream>

#include <fcntl.h>
#include <libgen.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "files.h"

std::atomic<bool> quit_requested{false};

// Copiar archivos
std::expected<void, std::system_error> copy_file(const std::string& src_path, const std::string& dest_path, mode_t dst_perms=0) {
	const char* srcpath = src_path.c_str();
	const char* destpath = dest_path.c_str();

	// Abrir archivo de ORIGEN
	int fd_origen = open(src_path.c_str(), O_RDONLY);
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
	  bytes_read = read(fd_origen, buffer.data() + total_read, size - total_read);
	    if (bytes_read == -1) {
		    return std::unexpected(std::system_error(errno, std::system_category(), "Error al leer el archivo de ORIGEN"));
		  }
	    else if (bytes_read == 0) {
		    break;
	    }
	  total_read += bytes_read;
	}
	buffer.resize(total_read);
	
	// Escritura
	ssize_t bytes_written;
	ssize_t total_written = 0;

	while (total_written < buffer.size()) {
		bytes_written = write(fd_destino, buffer.data() + total_written, buffer.size() - total_written);
		if (bytes_written == -1) {
		  return std::unexpected(std::system_error(errno, std::system_category(), "Error al escribir en el archivo de DESTINO"));
		}
		total_written += bytes_written;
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
  if (pid <= 1) return false;
  if (kill(pid, 0) == 0) return true;
  if (errno == ESRCH) return false;   // no existe
  // EPERM -> existe pero no tienes permisos para señalizarlo
  if (errno == EPERM) return true;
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
    quit_requested = true;
    break;
  case SIGINT:
    write(STDOUT_FILENO, "Señal de terminación recibida, cerrando...\n", 45);
    quit_requested = true;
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

// UNIDAD 3
struct ServerOptions {
  enum class CompressionType{
    NONE,
    GZIP, // -z
    BZIP2, // -j
    XZ // -x
  };
  CompressionType compression = CompressionType::NONE;
  std::string backup_dir;
  bool show_help = false;
};

enum class ParseArgsErrors {
  unknown_option,
  multiple_compression_options,
  too_many_arguments,
  missing_argument,
  too_many_directories
};

std::expected<ServerOptions, ParseArgsErrors> parse_arguments(int argc, char* argv[]) {
  // Error en el número de argumentos
  if (argc > 3) return std::unexpected(ParseArgsErrors::too_many_arguments);

  std::vector<std::string_view> args(argv + 1, argv + argc);
  ServerOptions options;
  if (argc == 1) return options;
  for (auto it = args.begin(), end = args.end(); it != end; ++it) {
    if (*it == "-h" || *it == "--help") {
      options.show_help = true;
      return options;
    } else if (*it == "-z" || *it == "-j" || *it == "-x") {
      auto next = std::next(it);
      if (next == args.end()) {
        return std::unexpected(ParseArgsErrors::missing_argument);
      }
      if (next->starts_with("-")) {
        return std::unexpected(ParseArgsErrors::multiple_compression_options);
      }
      options.backup_dir = std::string(*next);
      if (*it == "-z") {
        options.compression = ServerOptions::CompressionType::GZIP;
      } else if (*it == "-j") {
        options.compression = ServerOptions::CompressionType::BZIP2;
      } else if (*it == "-x") {
        options.compression = ServerOptions::CompressionType::XZ;
      }
      return options;
    } else if (!it->starts_with("-")) {
       auto next = std::next(it);
        if (next != args.end()) {
          return std::unexpected(ParseArgsErrors::too_many_directories);
        }
        options.backup_dir = std::string(*it);
        return options;
    } else {
      return std::unexpected(ParseArgsErrors::unknown_option);
    }
  }
  return options;
}

void print_usage() {
  std::println("Uso: backup-server [-z | -j | -x] [DIRECTORIO_DESTINO]");
  std::println("-z (opcional) Comprime los archivos usando gzip (extensión .gz).");
  std::println("-j (opcional) Comprime los archivos usando bzip2 (extensión .bz2).");
  std::println("-x (opcional) Comprime los archivos usando xz (extensión .xz).");
  std::println("DIRECTORIO_DESTINO (opcional) Ruta del directorio donde se guardarán las copias de seguridad.");
  std::println("Solo se puede especificar una comprensión a la vez.");
}

std::string get_compression_command(ServerOptions::CompressionType compression) {
  switch(compression) {
    case ServerOptions::CompressionType::NONE:
      return std::string();
    case ServerOptions::CompressionType::GZIP:
      return std::string("gzip");
    case ServerOptions::CompressionType::BZIP2:
      return std::string("bzip2");
    case ServerOptions::CompressionType::XZ:
      return std::string("xz");
  }
}

bool is_command_available(const std::string& command) {
  char* value = getenv("PATH");
  std::string variable_entorno;
  if (value) variable_entorno = std::string(value);
  else return false;
  std::stringstream ss(variable_entorno);
  std::string ruta;
  std::vector<std::string> vector_rutas;
  std::string ruta_absoluta;
  while(std::getline(ss, ruta, ':')) {
    ruta_absoluta = ruta + "/" + command;
    vector_rutas.push_back(ruta_absoluta);
  }
  for (auto& ruta_calculada : vector_rutas) {
    if (access(ruta_calculada.c_str(), X_OK) == 0) {
      return true;
    }
  }
  return false;
}

std::string get_compression_extension(ServerOptions::CompressionType compression) {
  switch(compression) {
    case ServerOptions::CompressionType::NONE:
      return "";
    case ServerOptions::CompressionType::GZIP:
      return ".gz";
    case ServerOptions::CompressionType::BZIP2:
      return ".bz2";
    case ServerOptions::CompressionType::XZ:
      return ".xz";
  }
}

enum class CopyFileCompressedError {
  command_access_denied,
  command_execution_failed,
  command_not_found,
  output_access_denied,
  process_creation_failed,
  pipe_creation_failed,
  unknown_error, 
  open_fd_failed,
  read_file_failed,
  write_file_failed
};

std::expected<void, CopyFileCompressedError> copy_file_compressed(
const std::string& src_path,
const std::string& dest_path,
const std::string& compression_command) {
  // Crea una tuberia anonima con pipe()
  int pipefd[2];
  int result = pipe(pipefd);
  if (result == -1) {
    return std::unexpected(CopyFileCompressedError::pipe_creation_failed);
  }
  std::println("Descriptor para lectura: {}", pipefd[0]);
  std::println("Descriptor para escritura: {}", pipefd[1]);
  
  // Crea un proceso hijo con fork()
  pid_t pid = fork();
  if (pid == -1) { // Error
    return std::unexpected(CopyFileCompressedError::process_creation_failed);
  } else if (pid == 0) { // Proceso hijo
    std::println("Comm: {}, Dest: {}", compression_command, dest_path);
    close(pipefd[1]);

    // Redirijo stdin a la tuberia (pipe[0])
    dup2(pipefd[0], 0);
    int fd = open(dest_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd == -1) {
      std::exit(128);
    }

    // Redirijo stdout al archivo de destino
    dup2(fd, 1); 
    close(fd);
    close(pipefd[0]);

    // Comando de compresion
    const char* args[] = {compression_command.c_str(), NULL};
    
    int ejecucion = execvp(compression_command.c_str(), (char* const*)args);
    if (ejecucion == -1) {
      if (errno == ENOENT) {
        std::exit(127);
      } else if (errno == EACCES || errno == ENOEXEC) {
        std::exit(126);
      } else std::exit(255);
    }
    std::exit(EXIT_SUCCESS);
  } else { // Proceso padre

    // Bloqueo la señal SIGPIPE
    sigset_t signal_set;
    sigemptyset(&signal_set);
    sigaddset(&signal_set, SIGPIPE);
    sigprocmask(SIG_BLOCK, &signal_set, NULL);
    close(pipefd[0]);

    // Lee el archivo de origen en bloques de 64 KB
    int fd_origen = open(src_path.c_str(), O_RDONLY);
    if (fd_origen == -1) {
      std::unexpected(CopyFileCompressedError::open_fd_failed);
    }
    // Buffer con tamaño fijo 16KB (65536 bytes)
    size_t size = 65536;
    std::vector<uint8_t> buffer;
    buffer.resize(size);

    // Lectura
    ssize_t bytes_read;
    ssize_t total_read = 0;

    while (total_read < size) {
      bytes_read = read(fd_origen, buffer.data() + total_read, size - total_read);
      std::cout << "numero " << bytes_read << std::endl;
        if (bytes_read == -1) {
    	    return std::unexpected(CopyFileCompressedError::read_file_failed);
        } else if (bytes_read == 0) {
    	    break;
        }
      total_read += bytes_read;
    }
    buffer.resize(total_read);

    // Escritura
    ssize_t bytes_written;
    ssize_t total_written = 0;

    while (total_written < buffer.size()) {
    	bytes_written = write(pipefd[1], buffer.data() + total_written, buffer.size() - total_written);
      std::println("write: {}", bytes_written);
    	if (bytes_written == -1) {
    	  return std::unexpected(CopyFileCompressedError::write_file_failed);
    	}
    	total_written += bytes_written;
    }
    close(pipefd[1]);
    close(fd_origen);
    int status;
    waitpid(pid, &status, 0);
    if (WIFEXITED(status)) {
      int exit_code = WEXITSTATUS(status);
      std::println("Hijo terminó con código {}", exit_code);
    } else if (WIFSIGNALED(status)) {
      int signal = WTERMSIG(status);
      std::println("Hijo terminado por señal {}", signal);
    }
  }
  return {};
}

// Convertir de enum a string
std::string convert_enum_string(CopyFileCompressedError error) {
  switch(error) {
    case CopyFileCompressedError::process_creation_failed: return "process_creation_failed";
    case CopyFileCompressedError::pipe_creation_failed: return "pipe_creation_failed";
    case CopyFileCompressedError::open_fd_failed: return "open_fd_failed";
    case CopyFileCompressedError::read_file_failed: return "read_file_failed";
    case CopyFileCompressedError::write_file_failed: return "write_file_failed";
    }
    return "invalid_error";
}

void run_server(int fifo_fd, const std::string& backup_dir, ServerOptions& config) {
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
  std::println("backup-server: compresion: {}", get_compression_command(config.compression));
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

    if (config.compression == ServerOptions::CompressionType::NONE) {
      auto resultado = copy_file(ruta_origen, ruta_destino);
      if (!resultado.has_value()) {
      std::println("error al hacer backup de {}: {}", ruta_origen, resultado.error().what());
      return;
      } else {
      std::println("backup completado: {} -> {}", ruta_origen, ruta_destino);
      }
    } else {
      std::string extension = get_compression_extension(config.compression);
      ruta_destino = ruta_destino + extension;
      std::string comando = get_compression_command(config.compression);
      auto resultado = copy_file_compressed(ruta_origen, ruta_destino, comando);
      if (!resultado.has_value()) {
      std::println("error al hacer backup comprimido de {}: {}", ruta_origen, convert_enum_string(resultado.error()));
      return;
      } else {
      std::println("backup comprimido completado: {} -> {}", ruta_origen, ruta_destino);
      }
    }
  }
  return;
}

int main(int argc, char* argv[]) {

  // Manejo de errores de argumentos
  auto arguments_result = parse_arguments(argc, argv);
  if (!arguments_result.has_value()) {
    switch(arguments_result.error()) {
      case ParseArgsErrors::missing_argument:
        std::println(stderr, "backup-server: error: falta un argumento.");
        break;
      case ParseArgsErrors::multiple_compression_options:
        std::println(stderr, "backup-server: error: varias opciones de compresión seleccionadas.");
        break;
      case ParseArgsErrors::too_many_arguments:
        std::println(stderr, "backup-server: error: demasiados argumentos.");
        break;
      case ParseArgsErrors::unknown_option:
        std::println(stderr, "backup-server: error: opción desconocida.");
        break;
      case ParseArgsErrors::too_many_directories:
        std::println(stderr, "backup-server: error: varios directorios seleccionados.");
        break;
      std::println("Uso: backup-server [-z | -j | -x] [DIRECTORIO_DESTINO]");
      return EXIT_FAILURE;
    }
  }

  // Continua ejecutandose el servidor
  ServerOptions options = arguments_result.value();
  if (options.show_help) {
    print_usage();
    return EXIT_SUCCESS;
  }

  // Verificar disponibilidad de los comandos
  switch (options.compression) {
    case ServerOptions::CompressionType::GZIP:
      if (!is_command_available("gzip")) {
        std::println(stderr, "backup-server: error: gzip no está instalado");
        return EXIT_FAILURE;
      }
      break;
    case ServerOptions::CompressionType::BZIP2:
      if (!is_command_available("bzip2")) {
        std::println(stderr, "backup-server: error: bzip2 no está instalado");
        return EXIT_FAILURE;
      }
      break;
    case ServerOptions::CompressionType::XZ:
      if (!is_command_available("xz")) {
        std::println(stderr, "backup-server: error: xz no está instalado");
        return EXIT_FAILURE;
      }
      break;
    default:
      break;
  }

  std::string directorio_destino;
  if (!options.backup_dir.empty()) {
    directorio_destino = options.backup_dir;
  } else {
    directorio_destino = std::filesystem::current_path();
  }

  std::string directorio_trabajo = get_work_dir_path();
  if (directorio_trabajo.empty()) {
    std::println("ERROR: la variable de entorno no existe.");
    return EXIT_FAILURE;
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
  if (file_exists(ruta_servidor)) { // Si el archivo existe, comprobar el pid
    auto servidor = read_server_pid(ruta_servidor);
    if (!servidor.has_value()) {
      std::println(stderr, "Error ({}): {}", servidor.error().code().value(),
    							servidor.error().what());
      return EXIT_FAILURE;
    }
    pid_t pid_servidor = servidor.value();
    if (is_server_running(pid_servidor)) { // Si hay un servidor ejecutandose
      std::println(stderr, "ERROR: Otro servidor está ejecutándose.");
      std::println("PID: {}", pid_servidor);
      return EXIT_FAILURE;
    } else { 
      std::println(stdout, "Advertencia: El archivo tiene un pid de un servidor anterior");
      unlink(ruta_servidor.c_str());
    }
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
    std::println(stderr, "Error ({}): {}", archivo.error().code().value(),
								archivo.error().what());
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
  run_server(fd_fifo, directorio_destino, options);
  close(fd_fifo); 
  return EXIT_SUCCESS;
}