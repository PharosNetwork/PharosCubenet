# Contributing Guide

Thank you for your interest in contributing to CubeNet! We welcome community contributors to participate in the project development.

## Code of Conduct

Please read and follow our [Code of Conduct](CODE_OF_CONDUCT.md) (if any) to maintain a friendly and professional communication environment.

## How to Contribute

### Reporting Issues

If you find a bug or have a feature request, please submit a report via GitHub Issues. Please include:
- Clear title and description
- Steps to reproduce (if it's a bug)
- Relevant environment information

### Submitting Code

1. **Fork the repository**: Click the Fork button in the top right of the GitHub repository page
2. **Clone the repository**:
   ```bash
   git clone https://github.com/<REPO_NAME>/CubeNet.git
   cd CubeNet
   ```
3. **Create a branch**: Create a feature branch based on `<OPENSOURCE_BRANCH_NAME>`
   ```bash
   git checkout -b feature/your-feature-name
   ```
4. **Make your changes**: Develop according to the code standards in this guide
5. **Commit your changes**:
   ```bash
   git add .
   git commit -m "Describe your changes"
   ```
6. **Push your branch**:
   ```bash
   git push origin feature/your-feature-name
   ```
7. **Create a Pull Request**: Create a PR on GitHub and describe your changes


## Code Standards

### C++ Code Style

The project follows Google's C++ coding style guide. Main rules:

- **Indentation**: 4 spaces, no tabs
- **Line width**: Maximum 120 characters
- **Naming**:
  - Classes: `UpperCamelCase` (e.g., `P2pNetwork`)
  - Functions: `lowerCamelCase` (e.g., `startNode`)
  - Variables: `lowerCamelCase` (e.g., `nodeId`)
  - Constants: `kConstantName` (e.g., `kMaxRetries`)
  - Macros/Enums: `UPPER_SNAKE_CASE`
- **Braces**: K&R style (opening brace on same line)
- **Spacing**: Space after keywords, no space after function names

See `.clang-format` file for detailed configuration.

### Code Format Check

```bash
# Format code with clang-format
clang-format -i your_file.cpp

# Check code style with cpplint
python tools/cpplint/cpplint.py your_file.cpp
```

### Comment Standards

- Public APIs must include documentation comments
- Complex logic should have inline comments
- For comments in multiple languages, Chinese is the governing version


## Commit Message Convention

Commit messages should clearly describe the changes. Recommended format:

```
<Type>: <Short description>

<Detailed description (optional)>

<Related Issue (optional)>
```

Types include:
- `feat`: New feature
- `fix`: Bug fix
- `docs`: Documentation update
- `style`: Code formatting adjustment
- `refactor`: Code refactoring
- `test`: Test related
- `chore`: Build/tool updates

## Review Process

1. **Automated Checks**: CI system will automatically run code format checks and unit tests
2. **Code Review**: Maintainers will review your code and may suggest changes
3. **Merge**: After passing review, your code will be merged into the main branch

## License

By contributing code, you agree that your contribution will be licensed under the [Apache 2.0](LICENSE) license.


Thank you for your contribution!
