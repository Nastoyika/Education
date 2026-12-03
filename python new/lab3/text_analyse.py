
import re
from pathlib import Path


# Регулярное выражение для поиска годов
YEAR_RE = re.compile(r"\b(?:17|18|19)\d{2}\b")

# Названия месяцев
MONTH = (
    r"(?:январ[ьяе]|феврал[ьяе]|март[ае]?|апрел[ьяе]|"
    r"ма[йяе]|июн[ьяе]|июл[ьяе]|август[ае]?|"
    r"сентябр[ьяе]|октябр[ьяе]|ноябр[ьяе]|декабр[ьяе])"
)

# Даты вида "9 февраля", "12 (23) октября", "5 [16] ноября"
DAY_MONTH_RE = re.compile(
    rf"\b(?:[1-9]|[12]\d|3[01])"
    rf"(?:\s*[\(\[]\d{{1,2}}[\)\]])?\s+{MONTH}\b",
    re.IGNORECASE
)

# Сокращения, точки которых не всегда завершают предложение
ABBR_RE = re.compile(
    r"\b(?:гг?|вв?|руб|коп|млн|млрд|тыс|др|т|д|п)\."
    r"(?=\s*[а-яё]|\s*\d|\s*[,;]|\s*[\]\)]|$)"
    r"|\b(?:см|нем|Дж)\.",
    re.IGNORECASE
)

# Инициалы, нумерация и границы предложений
INITIAL_RE = re.compile(r"(?<!\w)[А-ЯЁA-Z]\.")
NUMBER_RE = re.compile(r"^\s*(?:[1-9]|[12]\d)\.(?=\s)")

END_RE = re.compile(
    r"""[.!?](?:[»”"')\]]|\[\d+\])*\s+(?=[А-ЯЁA-Z«„"\d•])"""
)

COMPLETE_RE = re.compile(
    r"""[.!?;](?:[»”"\)\]]|\[\d+\])*$"""
)

# Временные символы для защиты знаков препинания
DOT = "\uE000"
QUOTE_SIGNS = {".": "\uE001", "!": "\uE002", "?": "\uE003"}


# Проверка предложения на наличие даты
def has_date(sentence):
    return bool(
        YEAR_RE.search(sentence) or DAY_MONTH_RE.search(sentence)
    )


# Восстановление исходных знаков препинания
def restore_punctuation(sentence):
    sentence = sentence.replace(DOT, ".")

    for sign, placeholder in QUOTE_SIGNS.items():
        sentence = sentence.replace(placeholder, sign)

    return sentence


# Последовательное выделение предложений
def split_sentences(text):
    for paragraph in text.splitlines():
        if not paragraph.strip():
            continue

        # Защищаем точки в сокращениях, инициалах и числах
        paragraph = ABBR_RE.sub(
            lambda m: m.group().replace(".", DOT), paragraph
        )
        paragraph = INITIAL_RE.sub(
            lambda m: m.group().replace(".", DOT), paragraph
        )
        paragraph = NUMBER_RE.sub(
            lambda m: m.group().replace(".", DOT), paragraph
        )
        paragraph = re.sub(r"(?<=\d)\.(?=\d)", DOT, paragraph)

        # Не разделяем внешнее предложение внутри кавычек «...»
        depth = 0
        protected = []

        for char in paragraph:
            if char == "«":
                depth += 1

            if depth and char in QUOTE_SIGNS:
                protected.append(QUOTE_SIGNS[char])
            else:
                protected.append(char)

            if char == "»":
                depth = max(0, depth - 1)

        paragraph = "".join(protected)

        # Поиск границ предложений
        start = 0

        for match in END_RE.finditer(paragraph):
            sentence = restore_punctuation(
                paragraph[start:match.end()].strip()
            )

            if COMPLETE_RE.search(sentence):
                yield sentence

            start = match.end()

        # Обработка последнего предложения в абзаце
        sentence = restore_punctuation(paragraph[start:].strip())

        if COMPLETE_RE.search(sentence):
            yield sentence


# Основная программа
def main():
    folder = Path(__file__).resolve().parent

    input_path = folder / "Екатерина II.txt"
    output_path = folder / "sentences_with_dates.txt"

    # Чтение исходного текста
    text = input_path.read_text(encoding="utf-8-sig")

    # Объединяем вводную фразу с продолжением после двоеточия
    text = re.sub(r":\s*\n(?=[А-ЯЁ«])", ": ", text)

    total = 0
    found = 0

    # Запись предложений с датами
    with output_path.open("w", encoding="utf-8") as file:
        for sentence in split_sentences(text):
            total += 1

            if has_date(sentence):
                file.write(sentence + "\n\n")
                found += 1

    print(f"Проанализировано предложений: {total}")
    print(f"Предложений с датами: {found}")
    print(f"Результат записан в: {output_path.name}")


if __name__ == "__main__":
    main()
