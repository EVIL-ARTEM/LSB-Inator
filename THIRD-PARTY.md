# Сторонние компоненты LSB-Inator 2.0

Исходные файлы учебного проекта сохраняют свои авторские права. Уведомления ниже относятся к использованным библиотекам. При распространении за пределы личной сборки проверьте условия поставки каждой библиотеки, включая предоставление соответствующих исходных кодов.

- LodePNG, Lode Vandevenne. Код входит в проект. Текст разрешения приведён в начале lodepng.h и lodepng.cpp.
- Qt 6.4.2, The Qt Company Ltd и участники Qt. Qt Base, Qt Translations, в архиве Linux также компоненты Qt Wayland. Библиотеки загружаются динамически. Доступен вариант лицензирования GNU LGPL 3.0. Исходные коды доступны в [архиве Qt](https://download.qt.io/archive/qt/6.4/6.4.2/submodules/).
- Nettle и Hogweed, Niels Möller и другие авторы. Nettle 3.8.1 в комплекте Linux и 3.10.x для Windows, GNU LGPL 3 или более поздняя версия. [Исходные коды](https://ftp.gnu.org/gnu/nettle/).
- GNU MP, Free Software Foundation и другие авторы. GMP 6.2.1 для Linux и 6.3.0 для Windows, GNU LGPL 3 или более поздняя версия. [Исходные коды](https://ftp.gnu.org/gnu/gmp/).
- zlib, Jean-loup Gailly, Mark Adler. [Проект и условия](https://zlib.net/).
- libjpeg-turbo 2.1.5 на Linux, лицензии IJG, BSD и zlib. This software is based in part on the work of the Independent JPEG Group. [Исходные коды](https://github.com/libjpeg-turbo/libjpeg-turbo). На Windows применяется системный Windows Imaging Component.
- GCC, MinGW-w64 и winpthreads. Для соответствующих частей GCC применимо исключение GCC Runtime Library Exception. В Windows-архиве тексты доступны в подкаталогах licenses. [GCC](https://gcc.gnu.org/), [MinGW-w64](https://www.mingw-w64.org/), [MSYS2](https://packages.msys2.org/).
- Для автономного архива Linux сведения о дополнительных библиотеках и ссылки на исходные пакеты Debian приведены в licenses/debian-sources.txt. Уведомления об авторах находятся в licenses/notices. Для пакета deb системные зависимости устанавливаются средствами ОС. Их уведомления доступны в /usr/share/doc.

Пользователь может заменять поставляемые динамические библиотеки совместимыми сборками и отлаживать изменения в пределах условий их лицензий. Основные тексты GPL 3 и LGPL 3 находятся в каталоге licenses бинарных комплектов. Для сборки Windows использованы Qt MinGW x64, библиотеки GNU из Git for Windows и среда выполнения MSYS2 UCRT64. Справочные уведомления о Nettle, GMP и Qt взяты из пакетов Debian и дополняют сведения об авторах. Исходные пакеты Windows доступны через [Git for Windows](https://github.com/git-for-windows/MINGW-packages) и [MSYS2](https://github.com/msys2/MINGW-packages).

Технические спецификации алгоритмов приведены в [RFC 9215](https://www.rfc-editor.org/rfc/rfc9215.html), [RFC 7801](https://www.rfc-editor.org/rfc/rfc7801.html) и [RFC 7836](https://www.rfc-editor.org/rfc/rfc7836.html). Форматы LI и прикладные контейнеры LSB-Inator разработаны для этого проекта. Программа не заявляет сертификацию, совместимость с квалифицированной подписью или защищённость от побочных каналов.
