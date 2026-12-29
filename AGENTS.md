# AGENTS.md

This file provides guidance for agentic coding assistants working on the TinyTools C++/Qt project.

## Build Commands

### Build the project
```bat
.\build.bat
```
Run it from the repo root. It sets up the MSVC environment, deletes and recreates `build/`, configures
a Release build with Ninja, compiles, and runs windeployqt into `build/Release/bin/`. Qt defaults to
`C:\Qt\6.10.3\msvc2022_64`; set `QTDIR` to use another install. Close any running TinyTools first, or
the copy step fails on the locked exe.

### Debug build
Ninja is single-config, so `--config Debug` has no effect. Configure a separate build directory with
`-DCMAKE_BUILD_TYPE=Debug`.

## Testing

### Run all tests
```bash
cd build
ctest --output-on-failure
```

### Run a single test
```bash
cd build
ctest -R test_config --output-on-failure
```
CTest puts the Qt DLLs on PATH; the test executables in `build/` don't start without them.

## Code Style Guidelines

### Naming Conventions
- **Classes**: PascalCase (e.g., `ClipboardManager`, `MainWindow`)
- **Functions/Methods**: camelCase (e.g., `getText()`, `initialize()`)
- **Member Variables**: `m_` prefix with camelCase (e.g., `m_resourceId`, `m_webView`)
- **Constants**: UPPER_SNAKE_CASE (e.g., `MAX_TEXT_LENGTH`, `DEFAULT_WIDTH`)
- **Signals**: camelCase (e.g., `pageLoaded()`, `hotkeyPressed()`)

### File Organization
Use `#pragma once` in headers. Structure: Q_OBJECT, public, public slots, signals, protected, private slots, private methods, member variables, Q_DISABLE_COPY.

```cpp
#pragma once
#include <QObject>

class MyClass : public QObject {
    Q_OBJECT
public:
    explicit MyClass(QObject* parent = nullptr);
private slots:
    void handleEvent();
signals:
    void valueChanged(const QString& value);
private:
    QString m_value;
    Q_DISABLE_COPY(MyClass)
};
```

### Memory Management
- Use `QPointer<T>` for QObject-owned pointers
- Use Qt's parent-child system for automatic cleanup
- Use `std::unique_ptr<T>` for non-QObject types
- Avoid manual `new`/`delete` when possible

### Signal-Slot Connections
Use modern Qt5+ syntax with function pointers. Use `Qt::UniqueConnection` to avoid duplicates.
```cpp
connect(sender, &Sender::signalName, receiver, &Receiver::slotName);
connect(sender, &Sender::signal, receiver, &Receiver::slot, Qt::UniqueConnection);
```

### Error Handling
- Use `try-catch` for exception-prone code
- Use Qt logging: `qDebug()`, `qInfo()`, `qWarning()`, `qCritical()`
- Return `bool` for success/failure
- Check return values and handle failures gracefully

### Constants and Configuration
Define constants in `src/app/Constants.h` using `constexpr`. Persist config as JSON through `AppConfig`, in `%APPDATA%\TinyTools\settings.json`.

### Formatting
- Indentation: match the file (both 2 and 4 spaces are in use); 4 spaces in new files, no tabs
- Opening brace on the same line for functions, classes and control structures
- Spaces around operators
- Maximum line length: 120 characters

### Platform-Specific Code
Use `#ifdef _WIN32` for Windows, `#ifdef __linux__` for Linux. Keep platform implementations minimal.

### Qt Best Practices
- Set `Q_OBJECT` macro first in QObject-derived classes
- Use `explicit` for single-argument constructors
- Override virtual functions with `override` keyword
- Use `Q_DISABLE_COPY` macro for QObject classes
- Prefer Qt containers (QString, QList, QVector) over STL

### Testing Guidelines
- Use QtTest framework with `test_*.cpp` naming in `tests/unit/`
- Use `QVERIFY()`, `QCOMPARE()` for assertions
- Use `QSignalSpy` for signal testing
- Clean up resources in `cleanupTestCase()`

## Architecture Notes
- **MVC Pattern**: UI layer, business logic (core/), data models (models/)
- **Signal-Slot**: Observer pattern for loose coupling
- **Singleton**: Optional pattern for configuration manager
- **Factory**: Component creation in Application class
- Main entry: `src/main.cpp` creates `Application` instance
- Config stored via `AppConfig` class in JSON
- WebView uses Qt WebEngine (Chromium-based)

## Development Workflow
1. Make changes following code style guidelines
2. Build: `.\build.bat` (also deploys the Qt DLLs)
3. Run tests: `ctest --output-on-failure`
4. Test manually if needed

## No Lint/Typecheck Configured
Rely on compiler warnings, Qt Creator's code analysis, and manual code review.
