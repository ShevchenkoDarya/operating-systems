#!/usr/bin/env bash
###############################################################################
# test.sh — Скрипт тестирования проекта file_sorter (Лабораторная работа №1)
#
# Описание:
#   Автоматическое тестирование демона file_sorter.
#   Включает: проверку сборки, функциональные тесты, проверку сигналов.
#
# Требования:
#   - Собранный исполняемый файл file_sorter
#   - Утилиты: kill, sleep, stat, grep
#
# Использование:
#   ./test.sh [опции]
#
# Опции:
#   -h, --help       Показать справку
#   -q, --quiet      Минимальный вывод
#   -s, --skip-build Пропустить этап сборки
#
# Автор: [Ваше Имя]
# Дата: 2026-12-20
# Версия: 1.0
###############################################################################

set -euo pipefail

# ============================================================================
# Константы
# ============================================================================
readonly PROJECT_NAME="file_sorter"
readonly TEST_DIR="/tmp/lab1_tests_$$"  # Уникальная директория для тестов
readonly TEST_CONFIG="${TEST_DIR}/test_daemon.conf"
readonly TEST_SRC_DIR="${TEST_DIR}/source"
readonly TEST_DST_DIR="${TEST_DIR}/destination"
readonly PID_FILE="sorter.pid"
readonly TEST_INTERVAL=3  # Короткий интервал для тестов

# Цвета
readonly COLOR_RESET='\033[0m'
readonly COLOR_GREEN='\033[0;32m'
readonly COLOR_RED='\033[0;31m'
readonly COLOR_BLUE='\033[0;34m'
readonly COLOR_YELLOW='\033[1;33m'

# Счетчики тестов
TESTS_PASSED=0
TESTS_FAILED=0
TESTS_TOTAL=0

# ============================================================================
# Функции логирования
# ============================================================================
log_info() {
    echo -e "${COLOR_BLUE}[INFO]${COLOR_RESET} $1"
}

log_success() {
    echo -e "${COLOR_GREEN}[PASS]${COLOR_RESET} $1"
    ((TESTS_PASSED++))
    ((TESTS_TOTAL++))
}

log_error() {
    echo -e "${COLOR_RED}[FAIL]${COLOR_RESET} $1"
    ((TESTS_FAILED++))
    ((TESTS_TOTAL++))
}

log_warning() {
    echo -e "${COLOR_YELLOW}[WARN]${COLOR_RESET} $1"
}

log_test() {
    echo -e "\n${COLOR_BLUE}=== ТЕСТ: $1 ===${COLOR_RESET}"
}

# ============================================================================
# Функция справки
# ============================================================================
show_help() {
    cat << EOF
Использование: $0 [ОПЦИИ]

Тестирование проекта ${PROJECT_NAME}.

Опции:
  -h, --help       Показать эту справку
  -q, --quiet      Минимальный вывод
  -s, --skip-build Пропустить этап сборки

Примеры:
  $0                 # Полный тест
  $0 --skip-build    # Тест без пересборки
EOF
}

# ============================================================================
# Функция очистки
# ============================================================================
cleanup() {
    log_info "Очистка тестовых данных..."
    
    # Останавливаем демон если он запущен
    if [[ -f "${PID_FILE}" ]]; then
        local pid
        pid=$(cat "${PID_FILE}" 2>/dev/null || echo "")
        if [[ -n "${pid}" ]] && kill -0 "${pid}" 2>/dev/null; then
            kill -TERM "${pid}" 2>/dev/null || true
            sleep 1
            kill -9 "${pid}" 2>/dev/null || true
        fi
        rm -f "${PID_FILE}"
    fi

    # Удаляем тестовую директорию
    rm -rf "${TEST_DIR}"
    
    log_info "Очистка завершена."
}

# Ловушка для очистки при выходе
trap cleanup EXIT

# ============================================================================
# Функция настройки тестового окружения
# ============================================================================
setup_test_environment() {
    log_info "Настройка тестового окружения..."

    # Создаем тестовые директории
    mkdir -p "${TEST_SRC_DIR}"
    mkdir -p "${TEST_DST_DIR}"

    # Создаем тестовые файлы
    echo "new file content" > "${TEST_SRC_DIR}/new_file.txt"
    echo "another new file" > "${TEST_SRC_DIR}/another_file.dat"
    
    # Создаем старый файл (меняем время модификации)
    echo "old file content" > "${TEST_SRC_DIR}/old_file.txt"
    touch -t 202001010000 "${TEST_SRC_DIR}/old_file.txt"  # Дата: 1 января 2020

    # Создаем конфигурационный файл
    cat > "${TEST_CONFIG}" << EOF
# Тестовая конфигурация
interval=${TEST_INTERVAL}
src_dir=${TEST_SRC_DIR}
dst_dir=${TEST_DST_DIR}
EOF

    log_success "Тестовое окружение настроено."
}

# ============================================================================
# Тест 1: Проверка сборки
# ============================================================================
test_build() {
    log_test "Проверка сборки"

    if [[ -f "${PROJECT_NAME}" ]]; then
        log_success "Исполняемый файл '${PROJECT_NAME}' существует."
    else
        log_error "Исполняемый файл '${PROJECT_NAME}' не найден. Запустите build.sh."
        exit 1
    fi

    # Проверяем, что файл исполняемый
    if [[ -x "${PROJECT_NAME}" ]]; then
        log_success "Файл '${PROJECT_NAME}' имеет права на выполнение."
    else
        log_error "Файл '${PROJECT_NAME}' не является исполняемым."
        exit 1
    fi
}

# ============================================================================
# Тест 2: Запуск демона
# ============================================================================
test_daemon_start() {
    log_test "Запуск демона"

    # Запускаем демон
    ./"${PROJECT_NAME}" "${TEST_CONFIG}" &
    local daemon_pid=$!

    sleep 2  # Ждем запуска

    # Проверяем, что процесс запущен
    if kill -0 "${daemon_pid}" 2>/dev/null; then
        log_success "Демон запущен (PID: ${daemon_pid})."
    else
        log_error "Демон не запустился."
        exit 1
    fi

    # Проверяем PID-файл
    if [[ -f "${PID_FILE}" ]]; then
        local pid_from_file
        pid_from_file=$(cat "${PID_FILE}")
        if [[ "${pid_from_file}" == "${daemon_pid}" ]]; then
            log_success "PID-файл создан корректно (PID: ${pid_from_file})."
        else
            log_error "PID в файле (${pid_from_file}) не совпадает с PID процесса (${daemon_pid})."
        fi
    else
        log_error "PID-файл не создан."
    fi

    # Сохраняем PID для дальнейших тестов
    echo "${daemon_pid}" > "${TEST_DIR}/daemon.pid"
}

# ============================================================================
# Тест 3: Проверка копирования файлов
# ============================================================================
test_file_copying() {
    log_test "Проверка копирования файлов"

    sleep $((TEST_INTERVAL + 2))  # Ждем больше одного интервала

    # Проверяем NEW директорию
    if [[ -f "${TEST_DST_DIR}/NEW/new_file.txt" ]]; then
        log_success "Файл 'new_file.txt' скопирован в NEW."
    else
        log_error "Файл 'new_file.txt' не найден в NEW."
    fi

    if [[ -f "${TEST_DST_DIR}/NEW/another_file.dat" ]]; then
        log_success "Файл 'another_file.dat' скопирован в NEW."
    else
        log_error "Файл 'another_file.dat' не найден в NEW."
    fi

    # Проверяем OLD директорию
    if [[ -f "${TEST_DST_DIR}/OLD/old_file.txt" ]]; then
        log_success "Файл 'old_file.txt' скопирован в OLD."
    else
        log_error "Файл 'old_file.txt' не найден в OLD."
    fi
}

# ============================================================================
# Тест 4: Проверка сигнала SIGHUP
# ============================================================================
test_sighup_signal() {
    log_test "Проверка сигнала SIGHUP (перезагрузка конфигурации)"

    local daemon_pid
    daemon_pid=$(cat "${TEST_DIR}/daemon.pid")

    # Изменяем конфигурацию
    cat > "${TEST_CONFIG}" << EOF
# Измененная конфигурация
interval=10
src_dir=${TEST_SRC_DIR}
dst_dir=${TEST_DST_DIR}
EOF

    # Отправляем SIGHUP
    if kill -HUP "${daemon_pid}" 2>/dev/null; then
        log_success "Сигнал SIGHUP отправлен успешно."
    else
        log_error "Не удалось отправить сигнал SIGHUP."
    fi

    sleep 2

    # Проверяем, что демон все еще работает
    if kill -0 "${daemon_pid}" 2>/dev/null; then
        log_success "Демон продолжает работу после SIGHUP."
    else
        log_error "Демон завершился после SIGHUP."
    fi
}

# ============================================================================
# Тест 5: Проверка сигнала SIGTERM
# ============================================================================
test_sigterm_signal() {
    log_test "Проверка сигнала SIGTERM (корректное завершение)"

    local daemon_pid
    daemon_pid=$(cat "${TEST_DIR}/daemon.pid")

    # Отправляем SIGTERM
    if kill -TERM "${daemon_pid}" 2>/dev/null; then
        log_success "Сигнал SIGTERM отправлен успешно."
    else
        log_error "Не удалось отправить сигнал SIGTERM."
    fi

    sleep 2

    # Проверяем, что демон завершился
    if ! kill -0 "${daemon_pid}" 2>/dev/null; then
        log_success "Демон корректно завершился."
    else
        log_error "Демон не завершился после SIGTERM."
        kill -9 "${daemon_pid}" 2>/dev/null || true
    fi

    # Проверяем, что PID-файл удален
    if [[ ! -f "${PID_FILE}" ]]; then
        log_success "PID-файл удален после завершения."
    else
        log_error "PID-файл не удален после завершения."
        rm -f "${PID_FILE}"
    fi
}

# ============================================================================
# Функция вывода результатов
# ============================================================================
print_results() {
    echo -e "\n${COLOR_BLUE}========================================${COLOR_RESET}"
    echo -e "${COLOR_BLUE}РЕЗУЛЬТАТЫ ТЕСТИРОВАНИЯ${COLOR_RESET}"
    echo -e "${COLOR_BLUE}========================================${COLOR_RESET}"
    echo -e "Всего тестов:    ${TESTS_TOTAL}"
    echo -e "Пройдено:        ${COLOR_GREEN}${TESTS_PASSED}${COLOR_RESET}"
    echo -e "Провалено:       ${COLOR_RED}${TESTS_FAILED}${COLOR_RESET}"
    echo -e "${COLOR_BLUE}========================================${COLOR_RESET}"

    if [[ ${TESTS_FAILED} -eq 0 ]]; then
        echo -e "${COLOR_GREEN}✓ Все тесты пройдены успешно!${COLOR_RESET}"
        exit 0
    else
        echo -e "${COLOR_RED}✗ Некоторые тесты провалены.${COLOR_RESET}"
        exit 1
    fi
}

# ============================================================================
# Главная функция
# ============================================================================
main() {
    local skip_build=false

    # Парсинг аргументов
    while [[ $# -gt 0 ]]; do
        case $1 in
            -h|--help)
                show_help
                exit 0
                ;;
            -s|--skip-build)
                skip_build=true
                shift
                ;;
            *)
                log_error "Неизвестная опция: $1"
                show_help
                exit 1
                ;;
        esac
    done

    echo -e "${COLOR_BLUE}========================================${COLOR_RESET}"
    echo -e "${COLOR_BLUE}ТЕСТИРОВАНИЕ ПРОЕКТА ${PROJECT_NAME}${COLOR_RESET}"
    echo -e "${COLOR_BLUE}========================================${COLOR_RESET}\n"

    # Настройка
    setup_test_environment

    # Тесты
    if [[ "${skip_build}" != true ]]; then
        test_build
    fi

    test_daemon_start
    test_file_copying
    test_sighup_signal
    test_sigterm_signal

    # Результаты
    print_results
}

# Запуск
main "$@"