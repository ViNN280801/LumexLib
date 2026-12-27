# Повтор запроса с исходной и измененной скоростью

Клиент отправляет команду `0x51`. Через 40 мс первое чтение завершается с записанной ошибкой `timeout`. Клиент повторяет команду. Теперь срок задает само приложение. Оно ждет ответ `0x31` до отметки 500 мс от начала записи. Так можно отдельно проверить реакцию на ошибку устройства и на истечение собственного таймера.

Для C++11 подключите `lumex::transport`, собранный с `LUMEX_TRANSPORT_WITH_TESTING=ON`. Заголовок `LumexPacedReplay.hpp` подключается отдельно. Действуют те же [правила проверки записи](replay.md), что и при обычном воспроизведении.

| Часы | Скорость | Повтор | Ответ | Срок приложения |
| --- | --- | --- | --- | --- |
| Реальные | 1.0 | 40 мс | 80 мс | 500 мс |
| Реальные | 2.0 | 20 мс | 40 мс | 250 мс |
| Виртуальные | 1.0 | 40 мс | 80 мс | 500 мс |

Все отметки отсчитываются от создания `paced_replay`. На реальных часах это самые ранние моменты обработки. На виртуальных часах `run_until` сам переходит к ближайшему событию. Передайте один источник времени в `paced_replay` и в таймер приложения. Метод `at` принимает смещение в микросекундах исходной записи и возвращает абсолютный срок с учетом скорости.

## Пример для одного потока выполнения

Сохраните пример как `timing.cpp`. Для всех трех вариантов он проверяет обе отправки, первый тайм-аут, байт ответа и итог строгого сравнения. В последнем запуске меняется только время ответа. Теперь таймер отменяет чтение, а ответ остается следующим обязательным событием.

```cpp
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <system_error>
#include <vector>

#include "lumex/applied/transport/LumexTransport"
#include "lumex/applied/transport/testing/LumexExchangeRecorder.hpp"
#include "lumex/applied/transport/testing/LumexExchangeReplay.hpp"
#include "lumex/applied/transport/testing/LumexPacedReplay.hpp"

namespace tr = lumex::applied::transport;
namespace tt = tr::testing;
using kind = tt::exchange_kind;
using status = tt::exchange_replay_status;
using tr::error::transport_errc;
using bytes_t = std::vector<std::uint8_t>;
using ms = std::chrono::milliseconds;

bool
check (tt::exchange_trace_t const &trace, tt::virtual_clock *clock,
       double speed, bool expect_late)
{
  asio::io_context io;
  auto source = clock ? clock->source () : tr::timing::steady_timer_source ();
  tt::paced_replay replay (trace, source, speed);
  auto stream = replay.make_stream (io.get_executor ());
  auto timer = source.make_timer (stream.get_strand ());
  auto deadline = replay.at (500000);
  bytes_t const request = { 0x51 };
  bytes_t reply (1);
  bool ready = false;
  bool expired = false;
  std::error_code result;
  std::size_t count = 0;
  auto wait = [&] {
    if (clock)
      return tt::run_until (io, *clock, [&] { return ready; }, ms (2000));
    if (io.stopped ())
      io.restart ();
    io.run_for (ms (2000));
    return ready;
  };
  auto finish = [&] (std::error_code ec, std::size_t n) {
    result = ec;
    count = n;
    ready = true;
  };
  stream.async_open ([&] (std::error_code ec) { finish (ec, 0); });
  if (!wait () || result)
    return false;
  for (int attempt = 1; attempt <= 2; ++attempt)
    {
      ready = false;
      stream.async_write_all (request, finish);
      if (!wait () || result || count != request.size ())
        return false;
      if (attempt == 2)
        timer.async_wait_until (deadline, [&] (std::error_code ec) {
          if (!ec && !ready)
            {
              expired = true;
              stream.cancel ();
            }
        });
      ready = false;
      stream.async_read_some (reply, [&] (std::error_code ec, std::size_t n) {
        timer.cancel ();
        finish (ec, n);
      });
      if (!wait ())
        return false;
      if (attempt == 1 && (result != transport_errc::timeout || count != 0))
        return false;
    }
  if (expect_late)
    return expired && result == transport_errc::cancelled && count == 0
           && replay.result ().status == status::pending
           && replay.result ().sequence == 5;
  if (expired || result || count != 1 || reply[0] != 0x31)
    return false;
  stream.close ();
  if (io.stopped ())
    io.restart ();
  io.poll ();
  return replay.result ().status == status::complete;
}

int
main ()
{
  tt::exchange_options_t options;
  options.copy_payload = true;
  tt::exchange_recorder recorder (tt::exchange_medium::stream, options);
  bytes_t const request = { 0x51 }, reply = { 0x31 };
  if (!recorder.record (0, 1, kind::open)
      || !recorder.record (0, 1, kind::write, request)
      || !recorder.record (40000, 1, kind::read, {}, transport_errc::timeout)
      || !recorder.record (40000, 1, kind::write, request)
      || !recorder.record (80000, 1, kind::read, reply)
      || !recorder.record (600000, 1, kind::close))
    return 1;
  auto trace = recorder.snapshot ();
  tt::virtual_clock clock;
  if (!check (trace, nullptr, 1.0, false)
      || !check (trace, nullptr, 2.0, false)
      || !check (trace, &clock, 1.0, false))
    return 2;
  trace.events[4].elapsed_us = 500001;
  return check (trace, &clock, 1.0, true) ? 0 : 3;
}
```

Код возврата 0 означает, что все четыре результата совпали с ожидаемыми. При задержке 500001 мкс ответ опаздывает на 1 мкс. В этом случае пример проверяет позицию 5 до закрытия. Закрытие с непрочитанным ответом приведет к расхождению. В случае успеха `close ()` обрабатывается сразу на очереди транспорта, без ожидания записанной отметки закрытия 600 мс.

## Что учитывать в своем клиенте

- Начинайте чтение заранее. Вызовы обрабатываются в порядке очереди транспорта, в том числе при равных отметках времени. Для потока чтение останавливается на границе события. Если одна отправка охватывает несколько событий, используйте `async_write_all`. Для отдельных сообщений вызовите `make_datagram` и используйте `async_send` и `async_receive`.
- Отмена в период ожидания завершает операции с `cancelled` и оставляет события в записи. Уже переданные в строгий имитатор операции сохраняют свой результат. Держите часы и буферы в живых до вызова обработчиков.
- Скорость должна быть конечной и положительной. Доли наносекунды округляются вверх. Неверная скорость и убывающие отметки приводят к `std::invalid_argument`, переполнение задержки или срока приводит к `std::overflow_error`.
- Для [проверок границы срока](deadline.md) используйте виртуальное время. Реальные часы зависят от нагрузки. В [тестах](../../tests/applied/transport/testing/LumexPacedReplay.cxx11.tests.cpp) сравнение на реальных часах запускается в Release без санитайзеров.

Из каталога сборки с включенными тестами выполните команды для C++11.

```sh
cmake --build . --parallel --target LumexTransportTestingCxx11Tests
ctest --output-on-failure -R '^transport[.]testing[.]LumexPaced(Replay|Transport)[.].*[.]cxx11$'
```
