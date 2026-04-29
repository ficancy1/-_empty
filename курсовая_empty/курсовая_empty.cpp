/**
 * Курсовая работа по ОАИП, 1 курс.
 * Тема 4: Система учёта реализации билетов на концерт.
 * Данные хранятся в бинарном файле concert_tickets.dat.
 * Все операции (сортировка, поиск, удаление) выполняются
 * непосредственно в файле, без загрузки всех записей в массив.
 */

#include <clocale>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <vector>

using namespace std;

namespace {

    // ─── Константы ───────────────────────────────────────────────────────────────

    constexpr const char* DATA_FILE = "concert_tickets.dat";
    constexpr const char* REPORT_FILE = "statistics_report.txt";

    constexpr const char* SEAT_TYPES[] = {
        "мягкие", "жёсткие", "премиум", "стоячие"
    };
    constexpr size_t SEAT_TYPE_COUNT = 4;

    constexpr const char* ZONES[] = {
        "Партер A", "Партер B", "Партер C",
        "Балкон 1", "Балкон 2",
        "VIP", "Ложа", "Фан-зона"
    };
    constexpr size_t ZONE_COUNT = 8;

    // ─── Структура записи ──────────────────────────────────────────────────────── 
    // Цены — целые числа (int32_t).
    // Размер: 64 + 4 + 4 + 64 + 1 = 137 байт (pack 1)

#pragma pack(push, 1)
    struct TicketRecord {
        char    zone[64]{};       // зона расположения
        int32_t free_seats{};    // количество свободных мест
        int32_t price{};         // стоимость билета (целое, рубли) ← изменено с double
        char    seat_type[64]{}; // тип кресел
        uint8_t concession{};    // 1 — льготный билет допустим, 0 — нет
    };
#pragma pack(pop)

    // ─── Вспомогательные функции ──────────────────────────────────────────────────

    streamoff record_offset(size_t idx) {
        return static_cast<streamoff>(idx * sizeof(TicketRecord));
    }

    bool read_record(fstream& f, size_t idx, TicketRecord& out) {
        f.clear();
        f.seekg(record_offset(idx));
        if (!f) return false;
        f.read(reinterpret_cast<char*>(&out), sizeof(TicketRecord));
        return f && f.gcount() == static_cast<streamsize>(sizeof(TicketRecord));
    }

    bool write_record(fstream& f, size_t idx, const TicketRecord& rec) {
        f.clear();
        f.seekp(record_offset(idx));
        if (!f) return false;
        f.write(reinterpret_cast<const char*>(&rec), sizeof(TicketRecord));
        f.flush();
        return static_cast<bool>(f);
    }

    bool swap_records(fstream& f, size_t i, size_t j) {
        if (i == j) return true;
        TicketRecord a{}, b{};
        if (!read_record(f, i, a) || !read_record(f, j, b)) return false;
        return write_record(f, i, b) && write_record(f, j, a);
    }

    size_t record_count(fstream& f) {
        f.clear();
        f.seekg(0, ios::end);
        auto sz = f.tellg();
        if (sz <= 0) return 0;
        return static_cast<size_t>(sz) / sizeof(TicketRecord);
    }

    void set_field(char* dst, size_t dst_size, const string& src) {
        memset(dst, 0, dst_size);
        memcpy(dst, src.c_str(), min(src.size(), dst_size - 1));
    }

    // Читает цену записи по индексу (int32_t)
    int32_t price_at(fstream& f, size_t idx) {
        TicketRecord r{};
        read_record(f, idx, r);
        return r.price;
    }

    // ─── Вспомогательное: сообщение при пустом файле ─────────────────────────────
    void print_empty_hint() {
        cout << "Записей нет. Добавьте запись вручную (пункт 3)"
            " или создайте случайные данные (пункт 2).\n";
    }

    // ─── Вывод одной записи (формат №N) ──────────────────────────────────────────
    void print_record(const TicketRecord& r, size_t display_num) {
        cout << "  №" << display_num
            << " | зона: [" << r.zone
            << "], мест: " << r.free_seats
            << ", цена: " << r.price << " руб."
            << ", тип: [" << r.seat_type
            << "], льгота: " << (r.concession ? "да" : "нет")
            << "\n";
    }

    // ─── Функции сравнения ────────────────────────────────────────────────────────

    int cmp_zone(fstream& f, size_t i, size_t j) {
        TicketRecord a{}, b{};
        read_record(f, i, a); read_record(f, j, b);
        return strncmp(a.zone, b.zone, sizeof(a.zone));
    }

    int cmp_seats(fstream& f, size_t i, size_t j) {
        TicketRecord a{}, b{};
        read_record(f, i, a); read_record(f, j, b);
        if (a.free_seats < b.free_seats) return -1;
        if (a.free_seats > b.free_seats) return  1;
        return 0;
    }

    int cmp_price(fstream& f, size_t i, size_t j) {
        TicketRecord a{}, b{};
        read_record(f, i, a); read_record(f, j, b);
        if (a.price < b.price) return -1;
        if (a.price > b.price) return  1;
        return 0;
    }

    // ─── Быстрая сортировка по зоне (схема Ломуто) ───────────────────────────────

    size_t lomuto_partition(fstream& f, size_t lo, size_t hi) {
        size_t i = lo;
        for (size_t j = lo; j < hi; ++j) {
            if (cmp_zone(f, j, hi) <= 0) {
                swap_records(f, i, j);
                ++i;
            }
        }
        swap_records(f, i, hi);
        return i;
    }

    void quicksort_by_zone(fstream& f, size_t lo, size_t hi) {
        if (lo >= hi) return;
        size_t p = lomuto_partition(f, lo, hi);
        if (p > 0) quicksort_by_zone(f, lo, p - 1);
        quicksort_by_zone(f, p + 1, hi);
    }

    // ─── Сортировка вставками по количеству свободных мест ───────────────────────

    void insertion_sort_by_free_seats(fstream& f, size_t n) {
        if (n <= 1) return;
        for (size_t i = 1; i < n; ++i) {
            size_t j = i;
            while (j > 0 && cmp_seats(f, j - 1, j) > 0) {
                swap_records(f, j - 1, j);
                --j;
            }
        }
    }

    // ─── Сортировка пузырьком по стоимости ───────────────────────────────────────

    void bubble_sort_by_price(fstream& f, size_t n) {
        if (n <= 1) return;
        for (size_t i = 0; i + 1 < n; ++i)
            for (size_t j = 0; j + 1 < n - i; ++j)
                if (cmp_price(f, j, j + 1) > 0)
                    swap_records(f, j, j + 1);
    }

    // ─── Линейный поиск по количеству свободных мест ─────────────────────────────

    void linear_search_free_seats(fstream& f, size_t n, int32_t target) {
        cout << "Линейный поиск: свободных мест == " << target << "\n";
        bool found = false;
        for (size_t i = 0; i < n; ++i) {
            TicketRecord r{};
            if (!read_record(f, i, r)) continue;
            if (r.free_seats == target) {
                found = true;
                print_record(r, i + 1);
            }
        }
        if (!found) cout << "  (ничего не найдено)\n";
    }

    // ─── Интерполяционный поиск по стоимости (int32_t) ───────────────────────────

    optional<size_t> interpolation_search_price(fstream& f, size_t n, int32_t key) {
        if (n == 0) return nullopt;

        bubble_sort_by_price(f, n); // предварительная сортировка

        size_t lo = 0, hi = n - 1;
        while (lo <= hi) {
            int32_t p_lo = price_at(f, lo);
            int32_t p_hi = price_at(f, hi);

            if (key < p_lo || key > p_hi) break;
            if (p_lo == p_hi) {
                return (p_lo == key) ? optional<size_t>(lo) : nullopt;
            }

            double pos = lo + static_cast<double>(hi - lo)
                * (key - p_lo) / (p_hi - p_lo);
            size_t mid = static_cast<size_t>(pos + 0.5);
            if (mid < lo) mid = lo;
            if (mid > hi) mid = hi;

            int32_t p_mid = price_at(f, mid);
            if (p_mid == key) return mid;
            if (p_mid < key) { lo = mid + 1; }
            else { if (mid == 0) break; hi = mid - 1; }
        }
        // резервный линейный проход
        for (size_t i = 0; i < n; ++i)
            if (price_at(f, i) == key) return i;
        return nullopt;
    }

    // ─── Поиск подходящих мест ────────────────────────────────────────────────────

    void find_suitable(fstream& f, size_t n,
        int32_t need_seats, bool need_concession) {
        bubble_sort_by_price(f, n);
        cout << "Подходящие зоны (мест >= " << need_seats
            << ", льгота: "
            << (need_concession ? "обязательна" : "не важна")
            << ") — по возрастанию цены:\n";

        bool found = false;
        for (size_t i = 0; i < n; ++i) {
            TicketRecord r{};
            if (!read_record(f, i, r)) continue;
            if (r.free_seats < need_seats) continue;
            if (need_concession && r.concession == 0) continue;
            found = true;
            print_record(r, i + 1);
        }
        if (!found) cout << "  (нет подходящих записей)\n";
    }

    // ─── Сортировка вектора индексов по убыванию мест ────────────────────────────

    void sort_indices_desc_seats(fstream& f, vector<size_t>& idx) {
        size_t m = idx.size();
        if (m <= 1) return;
        for (size_t i = 1; i < m; ++i) {
            size_t j = i;
            while (j > 0 && cmp_seats(f, idx[j - 1], idx[j]) < 0) {
                swap(idx[j - 1], idx[j]); --j;
            }
        }
    }

    // ─── Статистика по типу кресел ────────────────────────────────────────────────

    void statistics_by_seat_type(fstream& f, size_t n) {
        vector<string> types;
        for (size_t i = 0; i < n; ++i) {
            TicketRecord r{};
            if (!read_record(f, i, r)) continue;
            string t(r.seat_type);
            bool seen = false;
            for (const auto& x : types) if (x == t) { seen = true; break; }
            if (!seen) types.push_back(t);
        }

        ofstream report(REPORT_FILE, ios::app);
        if (!report) { cerr << "Не удалось открыть " << REPORT_FILE << "\n"; return; }

        report << "=== Статистика по типу кресел ===\n";
        report << "Всего записей: " << n << "\n\n";
        cout << "Статистика по типу кресел:\n";

        for (const auto& st : types) {
            vector<size_t> indices;
            int64_t sum = 0;

            for (size_t i = 0; i < n; ++i) {
                TicketRecord r{};
                if (!read_record(f, i, r)) continue;
                if (string(r.seat_type) != st) continue;
                indices.push_back(i);
                sum += r.price;
            }

            sort_indices_desc_seats(f, indices);
            size_t cnt = indices.size();
            double avg = cnt > 0 ? static_cast<double>(sum) / cnt : 0.0;

            report << "Тип: \"" << st << "\"\n";
            report << "  Вариантов: " << cnt << ", средняя цена: " << avg << " руб.\n";
            report << "  По убыванию свободных мест:\n";
            cout << "  Тип \"" << st << "\" — вариантов: " << cnt
                << ", средняя цена: " << avg << " руб.\n";

            for (size_t num = 0; num < indices.size(); ++num) {
                TicketRecord r{};
                read_record(f, indices[num], r);
                report << "    №" << (indices[num] + 1)
                    << " | зона: [" << r.zone
                    << "], мест: " << r.free_seats
                    << ", цена: " << r.price << " руб."
                    << ", льгота: " << (r.concession ? "да" : "нет")
                    << "\n";
                cout << "    "; print_record(r, indices[num] + 1);
            }
            report << "\n";
        }
        cout << "Отчёт дописан в: " << REPORT_FILE << "\n";
    }

    // ─── Вывод всех записей ───────────────────────────────────────────────────────

    void print_all(fstream& f, size_t n) {
        cout << "Всего записей: " << n << "\n";
        for (size_t i = 0; i < n; ++i) {
            TicketRecord r{};
            if (!read_record(f, i, r)) continue;
            print_record(r, i + 1);
        }
    }

    // ─── Случайное заполнение файла ───────────────────────────────────────────────

    void fill_random_data(fstream& f) {
        if (record_count(f) > 0) {
            cout << "Файл уже содержит данные.\n"
                << "Перезаписать существующие? 0 (нет) / 1 (да): ";
            int confirm = -1;
            cin >> confirm;
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            if (confirm != 1) { cout << "Отменено.\n"; return; }
        }

        cout << "Количество записей (1–100): ";
        int count = 0;
        cin >> count;
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        if (count < 1 || count > 100) { cout << "Недопустимое число.\n"; return; }

        srand(static_cast<unsigned>(time(nullptr)));

        f.close();
        {
            ofstream out(DATA_FILE, ios::binary | ios::trunc);
            if (!out) { cerr << "Ошибка создания файла.\n"; return; }

            for (int i = 0; i < count; ++i) {
                TicketRecord r{};
                set_field(r.zone, sizeof(r.zone), ZONES[rand() % ZONE_COUNT]);
                set_field(r.seat_type, sizeof(r.seat_type), SEAT_TYPES[rand() % SEAT_TYPE_COUNT]);
                r.free_seats = 1 + rand() % 150;
                r.price = 500 + rand() % 4501; // 500–5000 руб. целое
                r.concession = static_cast<uint8_t>(rand() % 2);
                out.write(reinterpret_cast<const char*>(&r), sizeof(r));
            }
        }
        f.open(DATA_FILE, ios::in | ios::out | ios::binary);
        cout << "Создано " << count << " случайных записей.\n"; // ← изменено
    }

    // ─── Добавление одной записи вручную ─────────────────────────────────────────

    void add_record_interactive(fstream& f) {
        TicketRecord r{};

        cout << "Зона: ";
        string zone; getline(cin, zone);
        set_field(r.zone, sizeof(r.zone), zone);

        cout << "Свободных мест: ";
        cin >> r.free_seats;

        cout << "Цена (руб., целое): ";
        cin >> r.price;
        cin.ignore(numeric_limits<streamsize>::max(), '\n');

        cout << "Тип кресел:\n";
        for (size_t i = 0; i < SEAT_TYPE_COUNT; ++i)
            cout << "  " << (i + 1) << " — " << SEAT_TYPES[i] << "\n";
        cout << "Выбор (1–4): ";
        int st = 0; cin >> st;
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        if (st < 1 || st >(int)SEAT_TYPE_COUNT) st = 1;
        set_field(r.seat_type, sizeof(r.seat_type), SEAT_TYPES[st - 1]);

        // 0 (нет) / 1 (да) — новый формат
        cout << "Льгота допустима? 0 (нет) / 1 (да): ";
        int lg = 0; cin >> lg;
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        r.concession = (lg == 1) ? 1 : 0;

        f.seekp(0, ios::end);
        f.write(reinterpret_cast<const char*>(&r), sizeof(r));
        f.flush();
        cout << "Запись добавлена.\n";
    }

    // ─── Удаление записей ─────────────────────────────────────────────────────────

    void delete_records(fstream& f, size_t n) {
        cout << "Что удалить?\n"
            << "  1 — все записи\n"
            << "  2 — одну запись по номеру (№)\n"
            << "Выбор: ";
        int mode = 0; cin >> mode;
        cin.ignore(numeric_limits<streamsize>::max(), '\n');

        if (mode == 1) {
            f.close();
            { ofstream out(DATA_FILE, ios::binary | ios::trunc); }
            f.open(DATA_FILE, ios::in | ios::out | ios::binary);
            cout << "Все записи удалены.\n";
            return;
        }

        if (mode == 2) {
            cout << "Номер записи для удаления (№1 – №" << n << "): №";
            size_t num = 0; cin >> num;
            cin.ignore(numeric_limits<streamsize>::max(), '\n');

            if (num < 1 || num > n) { cout << "Неверный номер.\n"; return; }
            size_t del = num - 1; // перевод в 0-индекс

            for (size_t i = del + 1; i < n; ++i) {
                TicketRecord r{};
                read_record(f, i, r);
                write_record(f, i - 1, r);
            }
            f.close();
            {
                vector<TicketRecord> tmp(n - 1);
                {
                    ifstream in(DATA_FILE, ios::binary);
                    for (size_t i = 0; i < n - 1; ++i)
                        in.read(reinterpret_cast<char*>(&tmp[i]), sizeof(TicketRecord));
                }
                ofstream out(DATA_FILE, ios::binary | ios::trunc);
                for (size_t i = 0; i < n - 1; ++i)
                    out.write(reinterpret_cast<const char*>(&tmp[i]), sizeof(TicketRecord));
            }
            f.open(DATA_FILE, ios::in | ios::out | ios::binary);
            cout << "Запись №" << num << " удалена.\n";
            return;
        }
        cout << "Неверный выбор.\n";
    }

    // ─── Открытие файла данных ────────────────────────────────────────────────────

    bool open_data_file(fstream& f) {
        f.open(DATA_FILE, ios::in | ios::out | ios::binary);
        if (f.is_open()) return true;
        f.clear();
        { ofstream create(DATA_FILE, ios::binary | ios::trunc); }
        f.open(DATA_FILE, ios::in | ios::out | ios::binary);
        return f.is_open();
    }

    // ─── Работа с текстовым отчётом ──────────────────────────────────────────────

    void clear_report() {
        ofstream f(REPORT_FILE, ios::out | ios::trunc);
        if (!f) { cerr << "Не удалось открыть " << REPORT_FILE << "\n"; return; }
        f << "=== Файл отчёта очищен ===\n";
        cout << "Отчёт очищен.\n";
    }

    void print_report() {
        ifstream f(REPORT_FILE);
        if (!f) { cout << "Файл " << REPORT_FILE << " не найден.\n"; return; }
        cout << "=== Содержимое " << REPORT_FILE << " ===\n";
        string line;
        while (getline(f, line)) cout << line << "\n";
        cout << "=== Конец отчёта ===\n";
    }

    // ─── Меню ─────────────────────────────────────────────────────────────────────

    void show_menu() {
        cout << "\n========================================\n"
            << "   Учёт билетов на концерт\n"
            << "========================================\n"
            << "  1  — Показать все записи\n"
            << "  2  — Создать случайные записи\n"
            << "  3  — Добавить запись вручную\n"
            << "  4  — Удалить записи\n"
            << "  5  — Быстрая сортировка по зоне\n"
            << "  6  — Сортировка вставками по числу мест\n"
            << "  7  — Сортировка пузырьком по стоимости\n"
            << "  8  — Линейный поиск по количеству мест\n"
            << "  9  — Интерполяционный поиск по стоимости\n"
            << "  10 — Подбор мест по количеству и льготе\n"
            << "  11 — Статистика по типу кресел (+ текстовый отчёт)\n"
            << "  12 — Показать отчёт в консоли\n"
            << "  13 — Очистить отчёт\n"
            << "  0  — Выход\n"
            << "========================================\n"
            << "Выбор: ";
    }

} // namespace

// ─── main ─────────────────────────────────────────────────────────────────────

int main() {
    setlocale(LC_ALL, "Russian");
    ios::sync_with_stdio(false);

    fstream file;
    if (!open_data_file(file)) {
        cerr << "Не удалось открыть файл данных.\n";
        return 1;
    }

    int choice = -1;
    while (choice != 0) {
        show_menu();
        if (!(cin >> choice)) break;
        cin.ignore(numeric_limits<streamsize>::max(), '\n');

        size_t n = record_count(file);

        switch (choice) {

        case 1:
            if (n == 0) { print_empty_hint(); break; }
            print_all(file, n); break;

        case 2:
            fill_random_data(file); break;

        case 3:
            add_record_interactive(file); break;

        case 4:
            if (n == 0) { print_empty_hint(); break; }
            delete_records(file, n); break;

        case 5:
            if (n < 2) { if (n == 0) print_empty_hint(); else cout << "Нужно минимум 2 записи.\n"; break; }
            quicksort_by_zone(file, 0, n - 1);
            cout << "Быстрая сортировка по зоне выполнена.\n"; break;

        case 6:
            if (n < 2) { if (n == 0) print_empty_hint(); else cout << "Нужно минимум 2 записи.\n"; break; }
            insertion_sort_by_free_seats(file, n);
            cout << "Сортировка вставками выполнена.\n"; break;

        case 7:
            if (n < 2) { if (n == 0) print_empty_hint(); else cout << "Нужно минимум 2 записи.\n"; break; }
            bubble_sort_by_price(file, n);
            cout << "Сортировка пузырьком выполнена.\n"; break;

        case 8: {
            if (n == 0) { print_empty_hint(); break; }
            cout << "Количество свободных мест для поиска: ";
            int32_t v{}; cin >> v;
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            linear_search_free_seats(file, n, v); break;
        }

        case 9: {
            if (n == 0) { print_empty_hint(); break; }
            cout << "Цена для поиска (руб., целое): ";
            int32_t p{}; cin >> p;
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            auto idx = interpolation_search_price(file, n, p);
            if (idx) {
                TicketRecord r{};
                read_record(file, *idx, r);
                cout << "Найдено: ";
                print_record(r, *idx + 1);
            }
            else {
                cout << "Запись с такой ценой не найдена.\n";
            }
            break;
        }

        case 10: {
            if (n == 0) { print_empty_hint(); break; }
            cout << "Нужно мест (минимум): ";
            int32_t seats{}; cin >> seats;
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            cout << "Нужен льготный билет? 0 (нет) / 1 (да): ";
            int lg{}; cin >> lg;
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            find_suitable(file, n, seats, lg == 1); break;
        }

        case 11:
            if (n == 0) { print_empty_hint(); break; }
            statistics_by_seat_type(file, n); break;

        case 12:
            print_report(); break;

        case 13:
            clear_report(); break;

        case 0: break;

        default:
            cout << "Неизвестный пункт меню.\n"; break;
        }
    }

    file.close();
    return 0;
}