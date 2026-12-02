"""Tests for Port/cmake/cp949_literals.py (run by CTest when Python is found)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "cmake"))
from cp949_literals import convert, encode_char  # noqa: E402

failures = 0


def check(name, source, expected):
    global failures
    got = convert(source)
    if got != expected:
        failures += 1
        print(f"FAIL {name}\n  source:   {source!r}\n  expected: {expected!r}\n  got:      {got!r}")


def octal(text):
    return "".join(f"\\{b:03o}" for b in text.encode("cp949"))


# The CP949 bytes of 메시지 (what MSVC /execution-charset:.949 emits).
assert "메시지".encode("cp949") == bytes([0xB8, 0xDE, 0xBD, 0xC3, 0xC1, 0xF6])

check("narrow literal", 'f("메시지");', f'f("{octal("메시지")}");')
check("ascii untouched", 'f("abc\\n", \'x\');', 'f("abc\\n", \'x\');')
check("escapes kept", 'f("\\"한\\"\\x41");', f'f("\\"{octal("한")}\\"\\x41");')
check("char literal", "int c = '가';", f"int c = '{octal('가')}';")
check("line comment", '// 한글 "x"\nf("가");', f'// 한글 "x"\nf("{octal("가")}");')
check("block comment", '/* "한" */ f("가");', f'/* "한" */ f("{octal("가")}");')
check("wide literal kept", 'f(L"한글", u8"한", u"한", U"한");', 'f(L"한글", u8"한", u"한", U"한");')
check("digit separator", "int v = 1'000'000; f(\"가\");", f"int v = 1'000'000; f(\"{octal('가')}\");")
check("hex separator", "auto v = 0x7FFF'FFFF; char c = 'a';", "auto v = 0x7FFF'FFFF; char c = 'a';")
check("adjacent digit", 'f("가1");', f'f("{octal("가")}1");')
check("not representable", 'f("€");', f'f("{encode_char("€")}");')
check("path with backslashes", 'f("유저인터페이스\\\\item\\\\%s.bmp");',
      f'f("{octal("유저인터페이스")}\\\\item\\\\%s.bmp");')

print("all checks passed" if failures == 0 else f"{failures} check(s) failed")
sys.exit(1 if failures else 0)
