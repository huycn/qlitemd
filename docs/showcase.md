# qlitemd rendering showcase

A tour of formulas, Mermaid diagrams, admonitions, task lists, tables and
code blocks. Toggle **View → GitHub-Style Admonitions** to compare the two
admonition sections below.

## 1. Formulas

Inline: Euler's identity $e^{i\pi} + 1 = 0$, the quadratic roots
$x = \frac{-b \pm \sqrt{b^2 - 4ac}}{2a}$, and a sum $\sum_{k=1}^{n} k = \frac{n(n+1)}{2}$.

Display:

$$
\int_{-\infty}^{\infty} e^{-x^2}\,dx = \sqrt{\pi}
$$

$$
\mathbf{A} =
\begin{pmatrix}
a_{11} & a_{12} & a_{13} \\
a_{21} & a_{22} & a_{23} \\
a_{31} & a_{32} & a_{33}
\end{pmatrix},
\qquad
\det(\mathbf{A} - \lambda \mathbf{I}) = 0
$$

$$
f(x) =
\begin{cases}
x^2 & \text{if } x \ge 0 \\
-x  & \text{otherwise}
\end{cases}
$$

$$
\nabla \times \mathbf{E} = -\frac{\partial \mathbf{B}}{\partial t},
\qquad
\nabla \cdot \mathbf{B} = 0
$$

## 2. Mermaid diagrams

### Flowchart

```mermaid
flowchart LR
    A[Markdown] --> B(mdhtml)
    B --> C{Formula?}
    C -- yes --> D[RaTeX / MathJax]
    C -- no --> E[HTML]
    D --> E
    E --> F[litehtml]
    F --> G((QWidget))
```

### Sequence diagram

```mermaid
sequenceDiagram
    participant U as User
    participant V as qtmdview
    participant P as Pipeline
    U->>V: Open README.md
    V->>P: Render(source)
    P-->>V: HTML + SVG assets
    V-->>U: Painted document
    U->>V: Edit file
    V->>P: Live reload
```

### Class diagram

```mermaid
classDiagram
    class MarkdownView {
      +SetTheme(theme)
      +SetAdmonitionMode(mode)
      +ScrollToAnchor(id)
    }
    class QLiteHtmlWidget
    class MdPipeline {
      +Run()
      +Cancel()
    }
    MarkdownView *-- QLiteHtmlWidget
    MarkdownView ..> MdPipeline : uses
```

### State diagram

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Parsing : load
    Parsing --> Rendering
    Rendering --> Ready
    Ready --> Parsing : file changed
    Ready --> [*]
```

### Gantt chart

```mermaid
gantt
    title qtmdview phases
    dateFormat YYYY-MM-DD
    section Core
    Skeleton        :done,    p1, 2026-09-01, 7d
    Opening files   :done,    p2, after p1, 10d
    section Polish
    Reading tools   :active,  p3, after p2, 14d
    Themes          :         p4, after p3, 7d
```

### Pie chart

```mermaid
pie title Lines of code
    "mdhtml" : 45
    "markdown_view" : 30
    "apps" : 20
    "tests" : 5
```

## 3. GitHub alerts

These render as admonitions only with **GitHub-Style Admonitions** on.

> [!NOTE]
> Useful information that users should know, even when skimming.

> [!TIP]
> Helpful advice for doing things better or more easily.

> [!IMPORTANT]
> Key information users need to know to achieve their goal.

> [!WARNING]
> Urgent info that needs immediate user attention to avoid problems.

> [!CAUTION]
> Advises about risks or negative outcomes of certain actions.

> [!NOTE] Text on the marker line
> GitHub does not treat this as an alert: it stays a plain blockquote.

## 4. MPE callouts

These render as callouts only with **GitHub-Style Admonitions** off.

> [!note] A custom title
> Inline text after the marker becomes the title.

> [!info]
> No title given, so the type name is used.

> [!tip] Tip with **formatting** and `code`
> Body with a formula $a^2 + b^2 = c^2$.

> [!important] Important
> Something you should not miss.

> [!warning] Warning
> Be careful here.

> [!caution] Caution
> Proceed slowly.

> [!danger] Danger
> This can break things.

> [!success] Success
> It worked.

> [!question] Question
> Why is the sky blue?

## 5. Task lists

- [x] Done item
- [ ] Open item
- [~] Partly done item
- [-] Dropped item
- Plain bullet in the same list
- [x] Item with children:
  - [ ] Nested open task
  - [x] Nested done task

## 6. Table

| Language   | Typing  | First appeared | Paradigm            |
|:-----------|:-------:|---------------:|---------------------|
| C++        | static  | 1985           | multi-paradigm      |
| Python     | dynamic | 1991           | multi-paradigm      |
| Rust       | static  | 2015           | systems, functional |
| JavaScript | dynamic | 1995           | event-driven        |
| Haskell    | static  | 1990           | purely functional   |

## 7. Code blocks

### C++

```cpp
#include <memory>
#include <string>

// Counts words, treating any run of non-space characters as one word.
template <typename It>
std::size_t CountWords(It begin, It end) {
  std::size_t count = 0;
  bool in_word = false;
  for (It it = begin; it != end; ++it) {
    const bool space = *it == ' ' || *it == '\n';
    if (!space && !in_word) {
      ++count;
    }
    in_word = !space;
  }
  return count;
}

int main() {
  const auto text = std::make_unique<std::string>("hello qlitemd world");
  return static_cast<int>(CountWords(text->begin(), text->end()));
}
```

### C

```c
#include <stdio.h>

typedef struct {
  int x, y;
} Point;

static int Dot(Point a, Point b) { return a.x * b.x + a.y * b.y; }

int main(void) {
  Point p = {3, 4};
  printf("dot = %d\n", Dot(p, p));
  return 0;
}
```

### Python

```python
from dataclasses import dataclass
from pathlib import Path


@dataclass
class Document:
    path: Path
    words: int = 0

    def load(self) -> str:
        text = self.path.read_text(encoding="utf-8")
        self.words = len(text.split())
        return text


if __name__ == "__main__":
    docs = [Document(p) for p in Path(".").glob("*.md")]
    for doc in sorted(docs, key=lambda d: d.path.name):
        doc.load()
        print(f"{doc.path.name:<30} {doc.words:>6} words")
```

### Rust

```rust
use std::collections::HashMap;

#[derive(Debug, Clone, Copy, PartialEq)]
enum Token {
    Word,
    Number(i64),
}

fn histogram(text: &str) -> HashMap<&str, usize> {
    let mut map = HashMap::new();
    for word in text.split_whitespace() {
        *map.entry(word).or_insert(0) += 1;
    }
    map
}

fn main() {
    let h = histogram("a b a c b a");
    println!("{:?}", h.get("a"));
}
```

### Go

```go
package main

import (
	"fmt"
	"sync"
)

func main() {
	var wg sync.WaitGroup
	results := make(chan int, 3)
	for i := 1; i <= 3; i++ {
		wg.Add(1)
		go func(n int) {
			defer wg.Done()
			results <- n * n
		}(i)
	}
	wg.Wait()
	close(results)
	for r := range results {
		fmt.Println(r)
	}
}
```

### C#

```csharp
using System;
using System.Linq;

public record Person(string Name, int Age);

public static class Program
{
    public static void Main()
    {
        var people = new[] { new Person("Ana", 31), new Person("Bo", 25) };
        var names = people.Where(p => p.Age > 26).Select(p => p.Name);
        Console.WriteLine(string.Join(", ", names));
    }
}
```

### TypeScript

```typescript
interface RenderOptions {
  theme: "light" | "dark";
  zoom?: number;
}

export async function render(path: string, opts: RenderOptions): Promise<string> {
  const source = await fetch(path).then((r) => r.text());
  const zoom = opts.zoom ?? 1.0;
  return `<div class="${opts.theme}" style="zoom:${zoom}">${source}</div>`;
}
```

### JavaScript

```javascript
const debounce = (fn, ms = 200) => {
  let timer = null;
  return (...args) => {
    clearTimeout(timer);
    timer = setTimeout(() => fn(...args), ms);
  };
};

window.addEventListener("resize", debounce(() => console.log("relayout")));
```

### Java

```java
import java.util.List;
import java.util.stream.Collectors;

public class Main {
    public static void main(String[] args) {
        List<String> langs = List.of("C++", "Rust", "Go", "Java");
        String joined = langs.stream()
            .filter(s -> s.length() <= 4)
            .map(String::toUpperCase)
            .collect(Collectors.joining(" | "));
        System.out.println(joined);
    }
}
```

### Kotlin

```kotlin
data class Task(val title: String, val done: Boolean = false)

fun main() {
    val tasks = listOf(Task("Write docs", true), Task("Fix bug"))
    tasks.filterNot { it.done }.forEach { println("TODO: ${it.title}") }
}
```

### Bash

```bash
#!/usr/bin/env bash
set -euo pipefail

build_dir="${1:-build/linux_qt6}"
cmake --build "$build_dir"
QT_QPA_PLATFORM=offscreen ctest --test-dir "$build_dir" -L MARKDOWN \
  --output-on-failure
echo "done: $(date +%F)"
```

### PowerShell

```powershell
$qt = "D:\Qt\6.8.3\msvc2022_64"
$env:PATH = "$qt\bin;$env:PATH"
$env:QT_PLUGIN_PATH = "$qt\plugins"
Get-ChildItem -Recurse -Filter *.md | ForEach-Object {
    Write-Host "Rendering $($_.Name)"
}
```

### SQL

```sql
SELECT d.path,
       COUNT(b.id) AS bookmarks,
       MAX(b.created_at) AS last_added
FROM documents AS d
LEFT JOIN bookmarks AS b ON b.document_id = d.id
WHERE d.path LIKE '%.md'
GROUP BY d.path
HAVING COUNT(b.id) > 0
ORDER BY bookmarks DESC;
```

### JSON

```json
{
  "theme": "dark",
  "zoom": 1.25,
  "recent": ["README.md", "CHANGELOG.md"],
  "renderer": { "formula": "auto", "mermaid": "native", "lineNumbers": true }
}
```

### YAML

```yaml
name: build
on: [push, pull_request]
jobs:
  linux:
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v4
      - run: cmake -S . -B build -G Ninja
      - run: cmake --build build
```

### CMake

```cmake
cmake_minimum_required(VERSION 3.16)
project(myapp LANGUAGES CXX)

find_package(qlitemd CONFIG REQUIRED)
add_executable(myapp main.cpp)
target_link_libraries(myapp PRIVATE qlitemd::mdhtml)
```

### HTML

```html
<!doctype html>
<html lang="en">
  <head>
    <meta charset="utf-8">
    <title>Preview</title>
  </head>
  <body>
    <main class="md-page"><h1 id="hello">Hello</h1></main>
  </body>
</html>
```

### CSS

```css
:root { --accent: #0969da; }

.task-list-item-checkbox.checked {
  background: rgba(9, 105, 218, 0.15);
  border-color: var(--accent);
}
```

### Diff

```diff
-ISANYOF(tmp+1, _T("xX "))
+ISANYOF(tmp+1, _T("xX ~"))
 CH(tmp+2) == _T(']')
```

### Plain text (no language)

```
No language tag: rendered without highlighting.
    Indentation is preserved.
```
