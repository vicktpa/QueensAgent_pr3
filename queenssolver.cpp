#include "QueensSolver.h"
#include <QThread>
#include <QElapsedTimer>
#include <set>
#include <algorithm>
#include <cmath>

const std::map<int, int> QueensSolver::s_expectedSolutions = {
    {1, 1}, {2, 0}, {3, 0}, {4, 2}, {5, 10}, {6, 4}, {7, 40},
    {8, 92}, {9, 352}, {10, 724}, {11, 2680}, {12, 14200},
    {13, 73712}, {14, 365596}, {15, 2279184}
};

QueensSolver::QueensSolver(int boardSize, QObject* parent)
    : QObject(parent)
    , m_boardSize(boardSize)
    , m_stopRequested(false)
    , m_isSolving(false)
    , m_knowledgeBase(nullptr)
    , m_useKnowledgeBase(false)
{
    m_fixedPositions.resize(m_boardSize);  // Изменено: resize вместо assign
    for (int i = 0; i < m_boardSize; ++i) {
        m_fixedPositions[i] = std::nullopt;
    }
    m_agentOrder.resize(m_boardSize);
    for (int i = 0; i < m_boardSize; ++i) {
        m_agentOrder[i] = i;
    }
}

QueensSolver::QueensSolver(int boardSize, KnowledgeBase* knowledgeBase, QObject* parent)
    : QObject(parent)
    , m_boardSize(boardSize)
    , m_stopRequested(false)
    , m_isSolving(false)
    , m_knowledgeBase(knowledgeBase)
    , m_useKnowledgeBase(true)
{
    m_fixedPositions.resize(m_boardSize);  // Изменено: resize вместо assign
    for (int i = 0; i < m_boardSize; ++i) {
        m_fixedPositions[i] = std::nullopt;
    }
    m_agentOrder.resize(m_boardSize);
    for (int i = 0; i < m_boardSize; ++i) {
        m_agentOrder[i] = i;
    }
}

QueensSolver::~QueensSolver() {
    stop();
}

int QueensSolver::getExpectedSolutionCount(int n) const
{
    auto it = s_expectedSolutions.find(n);
    return (it != s_expectedSolutions.end()) ? it->second : 0;
}

// ============================================================================
// Установка фиксированных позиций
// ============================================================================

void QueensSolver::setFixedPositions(const std::vector<std::optional<int>>& fixedPositions)
{
    m_fixedPositions.clear();
    m_fixedPositions.resize(m_boardSize);

    for (size_t i = 0; i < fixedPositions.size() && i < static_cast<size_t>(m_boardSize); ++i) {
        m_fixedPositions[i] = fixedPositions[i];
    }

    // Заполняем остальные nullopt
    for (int i = static_cast<int>(fixedPositions.size()); i < m_boardSize; ++i) {
        m_fixedPositions[i] = std::nullopt;
    }
}

void QueensSolver::calculateCostsForSolution(SolutionWithCost& solution) const
{
    if (!m_knowledgeBase) return;

    solution.totalWeight = 0;

    for (int col = 0; col < static_cast<int>(solution.positions.size()); ++col) {
        if (solution.positions[col] != -1) {
            int row = solution.positions[col] + 1;
            int weight = m_knowledgeBase->getPositionWeight(col, row);
            solution.totalWeight += weight;
        }
    }
}

// ============================================================================
// Основной метод поиска с учетом фиксаций и приоритетов
// ============================================================================

void QueensSolver::solve()
{
    if (m_isSolving) return;

    m_stopRequested = false;
    m_isSolving = true;
    m_allSolutions.clear();
    m_solutionsWithCost.clear();
    // Определяем логический порядок столбцов на основе приоритетов
    updateAgentOrder();
    // Проверяем фиксированные позиции
    bool hasFixed = false;
    for (int col = 0; col < m_boardSize; ++col) {
        if (m_fixedPositions[col].has_value()) {
            hasFixed = true;
        }
    }
    // Проверяем совместимость фиксированных позиций
    if (!areFixedPositionsValid()) {
        QString errorMsg = "Фиксированные позиции несовместимы! Ферзи атакуют друг друга.";
        Q_EMIT error(errorMsg);
        Q_EMIT finished(0);
        m_isSolving = false;
        return;
    }

    int expectedCount = getExpectedSolutionCount(m_boardSize);
    if (hasFixed) {
        expectedCount = 0; // Неизвестно сколько решений с фиксациями
    }

    std::vector<int> board(m_boardSize, -1);
    std::set<std::vector<int>> uniqueSolutions;

    QElapsedTimer timer;
    timer.start();
    const int MAX_TIME_MS = 120000;

    int solutionCount = 0;

    // Заполняем фиксированные позиции
    for (int col = 0; col < m_boardSize; ++col) {
        if (m_fixedPositions[col].has_value()) {
            board[col] = m_fixedPositions[col].value();
        }
    }

    // Находим первый нефиксированный столбец в логическом порядке
    int startIdx = 0;
    while (startIdx < m_boardSize && m_fixedPositions[m_agentOrder[startIdx]].has_value()) {
        startIdx++;
    }
    if (startIdx == m_boardSize) {
        // Все столбцы фиксированы - проверяем единственное решение
        if (isValidSolution(board)) {
            // Проверяем цветовую совместимость если используется БЗ
            bool colorCompatible = true;
            if (m_useKnowledgeBase && m_knowledgeBase) {
                colorCompatible = validateColorCompatibility(board);
            }
            if (colorCompatible) {
                uniqueSolutions.insert(board);
                solutionCount++;
                Q_EMIT solutionFound(board);
                Q_EMIT progressUpdated(solutionCount, expectedCount);
                QString solutionText = formatSolution(board, solutionCount);
                Q_EMIT solutionPrinted(solutionText);
            }
        } else {
            Q_EMIT error("Фиксированные позиции не образуют корректное решение");
        }
    } else {
        // Запускаем рекурсивный поиск с первого нефиксированного столбца
        findAllSolutions(startIdx, board, uniqueSolutions, solutionCount, expectedCount);
    }

    qint64 elapsed = timer.elapsed();

    if (elapsed > MAX_TIME_MS) {
        Q_EMIT error("Превышено время поиска");
    }

    // Сохраняем найденные решения
    m_allSolutions.assign(uniqueSolutions.begin(), uniqueSolutions.end());

    // Если используется база знаний, создаем решения с весами
    if (m_useKnowledgeBase && m_knowledgeBase) {
        m_solutionsWithCost.clear();
        for (const auto& sol : m_allSolutions) {
            SolutionWithCost solutionWithCost;
            solutionWithCost.positions = sol;
            solutionWithCost.colorMap = getColorsForSolution(sol);
            calculateCostsForSolution(solutionWithCost);
            m_solutionsWithCost.push_back(solutionWithCost);
        }
        Q_EMIT allSolutionsWithCostReady(m_solutionsWithCost);

        // Выводим статистику по цветам
        int redCount = 0, greenCount = 0, blueCount = 0;
        for (const auto& sol : m_solutionsWithCost) {
            if (!sol.colorMap.empty()) {
                switch (sol.colorMap.begin()->second) {
                case PositionColor::Red: redCount++; break;
                case PositionColor::Green: greenCount++; break;
                case PositionColor::Blue: blueCount++; break;
                }
            }
        }
    }

    // Отправляем сигналы о завершении
    if (!m_allSolutions.empty()) {
        Q_EMIT allSolutionsFound(m_allSolutions);
    }

    Q_EMIT finished(m_allSolutions.size());
    m_isSolving = false;
}

// ============================================================================
// Проверка совместимости фиксированных позиций
// ============================================================================

bool QueensSolver::areFixedPositionsValid() const
{
    for (int col1 = 0; col1 < m_boardSize; ++col1) {
        if (!m_fixedPositions[col1].has_value()) continue;

        int row1 = m_fixedPositions[col1].value();

        for (int col2 = col1 + 1; col2 < m_boardSize; ++col2) {
            if (!m_fixedPositions[col2].has_value()) continue;

            int row2 = m_fixedPositions[col2].value();

            if (row1 == row2) return false;
            if (std::abs(row1 - row2) == std::abs(col1 - col2)) return false;
        }
    }
    return true;
}

int QueensSolver::getFirstNonFixedColumn() const
{
    for (int col = 0; col < m_boardSize; ++col) {
        if (!m_fixedPositions[col].has_value()) {
            return col;
        }
    }
    return m_boardSize;
}

// ============================================================================
// Проверка валидности решения
// ============================================================================

bool QueensSolver::isValidSolution(const std::vector<int>& board) const
{
    for (int col1 = 0; col1 < m_boardSize; ++col1) {
        if (board[col1] == -1) continue;

        for (int col2 = col1 + 1; col2 < m_boardSize; ++col2) {
            if (board[col2] == -1) continue;

            if (board[col1] == board[col2]) return false;
            if (std::abs(board[col1] - board[col2]) == std::abs(col1 - col2)) return false;
        }
    }

    if (m_useKnowledgeBase && m_knowledgeBase) {
        int firstCol = -1;
        for (int i = 0; i < m_boardSize; ++i) {
            if (board[i] != -1) {
                firstCol = i;
                break;
            }
        }
        if (firstCol != -1) {
            PositionColor firstColor = m_knowledgeBase->getPositionColor(firstCol, board[firstCol] + 1);
            for (int i = firstCol + 1; i < m_boardSize; ++i) {
                if (board[i] != -1) {
                    PositionColor color = m_knowledgeBase->getPositionColor(i, board[i] + 1);
                    if (color != firstColor) return false;
                }
            }
        }
    }

    return true;
}

// ============================================================================
// Рекурсивный поиск с учетом логического порядка
// ============================================================================

void QueensSolver::findAllSolutions(int orderIdx, std::vector<int>& board,
                                    std::set<std::vector<int>>& uniqueSolutions,
                                    int& solutionCount, int expectedCount)
{
    if (m_stopRequested) return;

    if (orderIdx == m_boardSize) {
        // Все столбцы заполнены - проверяем решение
        if (isValidSolution(board) && uniqueSolutions.find(board) == uniqueSolutions.end()) {
            uniqueSolutions.insert(board);
            solutionCount++;
            emit solutionFound(board);
            emit progressUpdated(solutionCount, expectedCount);
            QString solutionText = formatSolution(board, solutionCount);
            emit solutionPrinted(solutionText);
        }
        return;
    }

    int col = m_agentOrder[orderIdx];

    // Если позиция фиксирована - пропускаем перебор
    if (m_fixedPositions[col].has_value()) {
        // Проверяем, что фиксированная позиция безопасна относительно уже размещенных ферзей
        int fixedRow = m_fixedPositions[col].value();
        if (isSafe(col, fixedRow, board) &&
            (!m_useKnowledgeBase || isColorCompatible(col, fixedRow, board))) {
            findAllSolutions(orderIdx + 1, board, uniqueSolutions, solutionCount, expectedCount);
        }
        return;
    }

    // Перебираем строки для текущего столбца
    for (int row = 0; row < m_boardSize; row++) {
        if (m_stopRequested) return;

        if (isSafe(col, row, board)) {
            if (m_useKnowledgeBase && m_knowledgeBase) {
                if (!isColorCompatible(col, row, board)) {
                    continue;
                }
            }

            board[col] = row;
            findAllSolutions(orderIdx + 1, board, uniqueSolutions, solutionCount, expectedCount);
            board[col] = -1;
        }
    }
}

bool QueensSolver::isSafe(int col, int row, const std::vector<int>& board) const
{
    // Проверяем конфликты со всеми уже размещенными ферзями
    for (int otherCol = 0; otherCol < m_boardSize; ++otherCol) {
        if (otherCol == col) continue;
        int otherRow = board[otherCol];
        if (otherRow == -1) continue;

        if (otherRow == row) return false;
        if (std::abs(otherRow - row) == std::abs(otherCol - col)) return false;
    }
    return true;
}

bool QueensSolver::isColorCompatible(int col, int row, const std::vector<int>& board) const
{
    if (!m_knowledgeBase) return true;

    PositionColor currentColor = m_knowledgeBase->getPositionColor(col, row + 1);

    for (int prevCol = 0; prevCol < col; prevCol++) {
        if (board[prevCol] != -1) {
            PositionColor prevColor = m_knowledgeBase->getPositionColor(prevCol, board[prevCol] + 1);
            if (currentColor != prevColor) {
                return false;
            }
        }
    }

    return true;
}

void QueensSolver::stop()
{
    m_stopRequested = true;
    int waitCount = 0;
    while (m_isSolving && waitCount < 100) {
        QThread::msleep(10);
        waitCount++;
    }
}

QString QueensSolver::formatSolution(const std::vector<int>& solution, int solutionNumber) const
{
    QString result;

    if (solutionNumber > 0) {
        result = QString("\n========================================");
        result += QString("\nРЕШЕНИЕ #%1").arg(solutionNumber);
        result += "\n========================================\n";
    }

    result += "Позиции: ";
    for (int i = 0; i < static_cast<int>(solution.size()); ++i) {
        if (solution[i] != -1) {
            char colLetter = 'A' + static_cast<char>(i);
            result += QString("%1%2").arg(colLetter).arg(solution[i] + 1);
            if (i < static_cast<int>(solution.size()) - 1) result += ", ";
        }
    }
    result += "\n";

    if (m_useKnowledgeBase && m_knowledgeBase && !solution.empty()) {
        int totalWeight = 0;

        for (int col = 0; col < static_cast<int>(solution.size()); ++col) {
            if (solution[col] != -1) {
                int row = solution[col] + 1;
                int weight = m_knowledgeBase->getPositionWeight(col, row);
                totalWeight += weight;
            }
        }

        result += QString("Общий вес решения: %1\n").arg(totalWeight);

        int firstCol = -1;
        for (int i = 0; i < static_cast<int>(solution.size()); i++) {
            if (solution[i] != -1) {
                firstCol = i;
                break;
            }
        }
        if (firstCol != -1) {
            PositionColor color = m_knowledgeBase->getPositionColor(firstCol, solution[firstCol] + 1);
            QString colorName;
            switch (color) {
            case PositionColor::Red:   colorName = "Красный"; break;
            case PositionColor::Green: colorName = "Зеленый"; break;
            case PositionColor::Blue:  colorName = "Синий"; break;
            }
            result += QString("Цвет решения: %1\n").arg(colorName);
        }
    }

    result += "----------------------------------------\n";

    return result;
}

bool QueensSolver::validateColorCompatibility(const std::vector<int>& solution) const
{
    if (!m_knowledgeBase) return true;
    if (solution.empty()) return false;

    int firstCol = -1;
    for (int i = 0; i < static_cast<int>(solution.size()); i++) {
        if (solution[i] != -1) {
            firstCol = i;
            break;
        }
    }
    if (firstCol == -1) return false;

    int firstRow = solution[firstCol] + 1;
    PositionColor requiredColor = m_knowledgeBase->getPositionColor(firstCol, firstRow);

    for (int col = 0; col < static_cast<int>(solution.size()); ++col) {
        if (solution[col] != -1) {
            int row = solution[col] + 1;
            PositionColor color = m_knowledgeBase->getPositionColor(col, row);
            if (color != requiredColor) {
                return false;
            }
        }
    }
    return true;
}

std::map<int, PositionColor> QueensSolver::getColorsForSolution(const std::vector<int>& solution) const
{
    std::map<int, PositionColor> colors;
    if (!m_knowledgeBase) return colors;

    for (int col = 0; col < static_cast<int>(solution.size()); ++col) {
        if (solution[col] != -1) {
            int row = solution[col] + 1;
            colors[col] = m_knowledgeBase->getPositionColor(col, row);
        }
    }
    return colors;
}

void QueensSolver::sortSolutionsByCost(bool ascending, int sortType)
{
    Q_UNUSED(sortType)

    if (!m_useKnowledgeBase || m_solutionsWithCost.empty()) return;

    if (ascending) {
        std::sort(m_solutionsWithCost.begin(), m_solutionsWithCost.end(),
                  [](const SolutionWithCost& a, const SolutionWithCost& b) {
                      return a.totalWeight < b.totalWeight;
                  });
    } else {
        std::sort(m_solutionsWithCost.begin(), m_solutionsWithCost.end(),
                  [](const SolutionWithCost& a, const SolutionWithCost& b) {
                      return a.totalWeight > b.totalWeight;
                  });
    }

    m_allSolutions.clear();
    for (const auto& sol : m_solutionsWithCost) {
        m_allSolutions.push_back(sol.positions);
    }

    Q_EMIT sortingCompleted(m_solutionsWithCost.size(), ascending);
}

void QueensSolver::recalculateAllWeights()
{
    if (!m_useKnowledgeBase || !m_knowledgeBase) return;

    for (auto& sol : m_solutionsWithCost) {
        int totalWeight = 0;
        for (int col = 0; col < static_cast<int>(sol.positions.size()); ++col) {
            if (sol.positions[col] != -1) {
                int row = sol.positions[col] + 1;
                totalWeight += m_knowledgeBase->getPositionWeight(col, row);
            }
        }
        sol.totalWeight = totalWeight;
    }

    Q_EMIT sortingCompleted(m_solutionsWithCost.size(), true);
}

// ============================================================================
// Установка менеджера приоритетов
// ============================================================================

void QueensSolver::setPriorityManager(PriorityManager* manager) {
    m_priorityManager = manager;
}

// ============================================================================
// Обновление логического порядка столбцов на основе приоритетов
// ============================================================================

/**
 *  Определяет порядок перебора столбцов при поиске
 *
 *  Приоритеты:
 *  1. Фиксированные позиции (наивысший приоритет)
 *  2. Заданные приоритеты (1 - наивысший, 10 - низший)
 *  3. Обычный порядок (слева направо) для столбцов без приоритета
 */
void QueensSolver::updateAgentOrder()
{
    m_agentOrder.clear();
    for (int i = 0; i < m_boardSize; ++i) {
        m_agentOrder.push_back(i);
    }

    if (!m_priorityManager) {
        return;
    }

    // Сортируем столбцы по приоритету
    std::sort(m_agentOrder.begin(), m_agentOrder.end(), [this](int a, int b) {
        int prioA = m_priorityManager->getPriority(a);
        int prioB = m_priorityManager->getPriority(b);

        // Фиксированные позиции получают наивысший приоритет
        bool fixedA = m_fixedPositions[a].has_value();
        bool fixedB = m_fixedPositions[b].has_value();

        if (fixedA && !fixedB) return true;
        if (!fixedA && fixedB) return false;

        // 0 означает "нет приоритета" - они идут после всех приоритетных
        if (prioA == 0 && prioB > 0) return false;
        if (prioA > 0 && prioB == 0) return true;
        if (prioA > 0 && prioB > 0) return prioA < prioB;

        // Оба без приоритета и не фиксированы - сохраняем исходный порядок
        return a < b;
    });
}
