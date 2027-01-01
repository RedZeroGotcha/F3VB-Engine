"""v23.3: todo .cpp/.h do jogo que inclui <windows.h> define NOMINMAX antes (o windows.h do SDK da Microsoft cria as macros
min/max e quebra std::min/std::max: erro C2589 do MSVC no build.bat do v23.2, que o build cruzado com mingw nao pegava)."""
import pathlib, re, unittest

RAIZ = pathlib.Path(__file__).resolve().parents[3]

class TestWindowsHeaders(unittest.TestCase):
    def test_nominmax_antes_do_windows_h(self):
        ruins = []
        for pasta in ("viewer/src", "src"):
            for f in sorted((RAIZ / pasta).rglob("*")):
                if f.suffix not in (".cpp", ".h", ".hpp"):
                    continue
                linhas = f.read_text(encoding="utf-8", errors="replace").splitlines()
                for i, l in enumerate(linhas):
                    if re.match(r'\s*#\s*include\s*<(windows|Windows)\.h>', l):
                        if not any(re.match(r'\s*#\s*define\s+NOMINMAX\b', x) for x in linhas[:i]):
                            ruins.append(f"{f.relative_to(RAIZ)}:{i + 1}")
                        break
        self.assertEqual(ruins, [], "inclui <windows.h> sem #define NOMINMAX antes: " + ", ".join(ruins))

if __name__ == "__main__":
    unittest.main()
