#!/usr/bin/env bash
###############################################################################
# build.sh — Скрипт сборки проекта file_sorter (Лабораторная работа №1)
#
# Описание:
#   Компилирует исходные файлы C++17 в исполняемый файл file_sorter.
#   Использует g++ с флагами -Wall -Werror для строгой проверки кода.
#   Автоматически очищает промежуточные файлы сборки.
#
# Требования:
#   - g++ 7.0 или новее (с поддержкой C++17)
#   - Стандартная утилита make (опционально)
#
# Использование:
#   ./build.sh [опции]
#
# Опции:
#   -h, --help     Показать справку
#   -c, --clean    Только очистить артефакты сборки
#   -v, --verbose  Выводить подробную информацию о компиляции
#
# Автор: [Ваше Имя]
# Дата: 2026-12-20
# Версия: 1.0
###############################################################################

set -euo pipefail  # Строгая обработка ошибок: exit on error, undefined vars, pipe failures

# ============================================================================
# Константы и переменные окружения
# ============================================================================
readonly PROJECT_NAME="file_sorter"
readonly COMPILER="${CXX:-g++}"  # Используем переменную CXX если задана, иначе g++
readonly CXX_STANDARD="17"
readonly CXX_FLAGS="-std=c++${CXX_STANDARD} -Wall -Werror -O2"
readonly INCLUDE_DIR="include"
readonly SRC_DIR="src"
readonly OUTPUT_FILE="${PROJECT_NAME}"

# Цвета для вывода (если терминал поддерживает)
readonly COLOR_RESET='\033[0m'
readonly COLOR_GREEN='\033[0;32m'
readonly COLOR_RED='\033[0;31m'
readonly COLOR_BLUE='\033[0;34m'
readonly COLOR_YELLOW='\033[1;33m'

# ============================================================================
# Функции логирования
# ============================================================================
log_info() {
    echo -e "${COLOR_BLUE}[INFO]${COLOR_RESET} $1"
}

log_success() {
    echo -e "${COLOR_GREEN}[SUCCESS]${COLOR_RESET} $1"
}

log_error() {
    echo -e "${COLOR_RED}[ERROR]${COLOR_RESET} $1" >&2
}

log_warning() {
    echo -e "${COLOR_YELLOW}[WARNING]${COLOR_RESET} $1"
}

# ============================================================================
# Функция справки
# ============================================================================
show_help() {
    cat << EOF
Использование: $0 [ОПЦИИ]

Сборка проекта ${PROJECT_NAME}.

Опции:
  -h, --help     Показать эту справку
  -c, --clean    Только очистить артефакты сборки
  -v, --verbose  Выводить подробную информацию о компиляции

Примеры:
  $0                 # Обычная сборка
  $0 --clean         # Очистка артефактов
  CXX=clang++ $0     # Сборка с clang++
EOF
}

# ============================================================================
# Функция проверки зависимостей
# ============================================================================
check_dependencies() {
    log_info "Проверка зависимостей..."

    if ! command -v "${COMPILER}" &> /dev/null; then
        log_error "Компилятор '${COMPILER}' не найден. Установите g++ 7+ или clang++ 5+."
        exit 1
    fi

    # Проверяем версию компилятора
    local version
    version=$("${COMPILER}" --version | head -n1 | grep -oP '\d+\.\d+' | head -n1)
    log_info "Используется компилятор: ${COMPILER} версии ${version}"

    # Проверяем наличие исходных файлов
    if [[ ! -d "${SRC_DIR}" ]]; then
        log_error "Директория исходных файлов '${SRC_DIR}' не найдена."
        exit 1
    fi

    if [[ ! -d "${INCLUDE_DIR}" ]]; then
        log_error "Директория заголовочных файлов '${INCLUDE_DIR}' не найдена."
        exit 1
    fi

    log_success "Все зависимости удовлетворены."
}

# ============================================================================
# Функция очистки артефактов
# ============================================================================
clean_artifacts() {
    log_info "Очистка артефактов сборки..."

    # Удаляем исполняемый файл
    if [[ -f "${OUTPUT_FILE}" ]]; then
        rm -f "${OUTPUT_FILE}"
        log_info "Удален: ${OUTPUT_FILE}"
    fi

    # Удаляем объектные файлы
    find . -maxdepth 2 -name "*.o" -type f -delete 2>/dev/null || true

    # Удаляем временные файлы
    find . -maxdepth 2 -name "*.tmp" -type f -delete 2>/dev/null || true

    log_success "Очистка завершена."
}

# ============================================================================
# Функция сборки
# ============================================================================
build_project() {
    local verbose=false
    if [[ "${1:-}" == "--verbose" ]]; then
        verbose=true
    fi

    log_info "Начало сборки проекта '${PROJECT_NAME}'..."
    log_info "Компилятор: ${COMPILER}"
    log_info "Стандарт: C++${CXX_STANDARD}"
    log_info "Флаги: ${CXX_FLAGS}"

    # Собираем список исходных файлов
    local src_files=()
    for file in "${SRC_DIR}"/*.cpp; do
        if [[ -f "${file}" ]]; then
            src_files+=("${file}")
        fi
    done

    if [[ ${#src_files[@]} -eq 0 ]]; then
        log_error "Исходные файлы не найдены в директории '${SRC_DIR}'."
        exit 1
    fi

    log_info "Найдены исходные файлы: ${src_files[*]}"

    # Формируем команду компиляции
    local compile_cmd="${COMPILER} ${CXX_FLAGS} -I${INCLUDE_DIR}"
    for file in "${src_files[@]}"; do
        compile_cmd+=" ${file}"
    done
    compile_cmd+=" -o ${OUTPUT_FILE}"

    # Выводим команду в verbose режиме
    if [[ "${verbose}" == true ]]; then
        log_info "Команда компиляции: ${compile_cmd}"
    fi

    # Выполняем компиляцию
    if eval "${compile_cmd}"; then
        log_success "Сборка завершена успешно: ${OUTPUT_FILE}"
        
        # Проверяем, что файл создан
        if [[ -f "${OUTPUT_FILE}" ]]; then
            local file_size
            file_size=$(stat -c%s "${OUTPUT_FILE}" 2>/dev/null || stat -f%z "${OUTPUT_FILE}" 2>/dev/null)
            log_info "Размер исполняемого файла: ${file_size} байт"
        fi
    else
        log_error "Ошибка компиляции. Проверьте исходный код."
        exit 1
    fi
}

# ============================================================================
# Главная функция
# ============================================================================
main() {
    # Парсинг аргументов
    local clean_only=false
    local verbose=false

    while [[ $# -gt 0 ]]; do
        case $1 in
            -h|--help)
                show_help
                exit 0
                ;;
            -c|--clean)
                clean_only=true
                shift
                ;;
            -v|--verbose)
                verbose=true
                shift
                ;;
            *)
                log_error "Неизвестная опция: $1"
                show_help
                exit 1
                ;;
        esac
    done

    # Проверка зависимостей
    check_dependencies

    # Очистка артефактов
    clean_artifacts

    # Если только очистка, завершаем
    if [[ "${clean_only}" == true ]]; then
        exit 0
    fi

    # Сборка проекта
    if [[ "${verbose}" == true ]]; then
        build_project "--verbose"
    else
        build_project
    fi

    log_success "Проект '${PROJECT_NAME}' успешно собран."
    log_info "Запуск: ./${OUTPUT_FILE} [путь_к_конфигу]"
}

# Запуск главной функции
main "$@"