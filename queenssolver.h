#ifndef QUEENSSOLVER_H
#define QUEENSSOLVER_H

#include <QObject>
#include <vector>
#include <atomic>
#include <map>
#include <set>
#include <optional>
#include "KnowledgeBase.h"
#include "PriorityManager.h"

/**
 *  Структура для хранения решения с дополнительной информацией
 *  Используется при работе с базой знаний
 */
struct SolutionWithCost {
    std::vector<int> positions;              ///< Позиции ферзей (индекс - столбец, значение - строка)
    int totalWeight = 0;                     ///< Суммарный вес решения
    std::map<int, PositionColor> colorMap;   ///< Цвета ферзей (ключ - столбец)

    bool operator<(const SolutionWithCost& other) const {
        return totalWeight < other.totalWeight;
    }

    bool operator>(const SolutionWithCost& other) const {
        return totalWeight > other.totalWeight;
    }
};

/**
 *  Класс для поиска решений задачи о N ферзях
 *
 * Выполняет поиск всех решений с учетом:
 * - Обычных правил (ферзи не атакуют друг друга)
 * - Базы знаний (все ферзи должны быть одного цвета)
 * - Фиксированных позиций (некоторые ферзи не двигаются)
 * - Приоритетов столбцов (определяют порядок перебора)
 *
 * Поиск выполняется рекурсивно с оптимизациями для ускорения.
 */
class QueensSolver : public QObject
{
    Q_OBJECT

public:
    explicit QueensSolver(int boardSize, QObject* parent = nullptr);
    explicit QueensSolver(int boardSize, KnowledgeBase* knowledgeBase,
                          QObject* parent = nullptr);
    ~QueensSolver();

    int getBoardSize() const { return m_boardSize; }

    /**
     *  Устанавливает фиксированные позиции для поиска
     *  fixedPositions Вектор optional значений, где индекс - столбец
     *                 значение - строка (0-индексация) или nullopt
     */
    void setFixedPositions(const std::vector<std::optional<int>>& fixedPositions);

    /**
     *  Устанавливает менеджер приоритетов для определения порядка перебора
     *  manager Указатель на PriorityManager
     */
    void setPriorityManager(PriorityManager* manager);

    /**
     *  Пересчитывает веса всех найденных решений
     *  Вызывается при изменении весов в базе знаний
     */
    void recalculateAllWeights();

    /**
     *  Отладочный вывод фиксированных позиций
     */
    void debugFixedPositions() const;

public slots:
    /**
     *  Запускает поиск всех решений
     *  Выполняется в отдельном потоке, не блокирует UI
     */
    void solve();

    /**
     *  Останавливает текущий поиск
     */
    void stop();

    /**
     *  Сортирует найденные решения по весу
     *  ascending true - по возрастанию, false - по убыванию
     *  sortType Тип сортировки (зарезервировано для будущего использования)
     */
    void sortSolutionsByCost(bool ascending = true, int sortType = 0);

    const std::vector<std::vector<int>>& getAllSolutions() const { return m_allSolutions; }
    const std::vector<SolutionWithCost>& getSolutionsWithCost() const { return m_solutionsWithCost; }

signals:
    void solutionFound(const std::vector<int>& solution);           ///< Найдено новое решение
    void solutionWithCostFound(const SolutionWithCost& solution);   ///< Найдено решение с весом
    void progressUpdated(int current, int total);                   ///< Обновление прогресса
    void finished(int totalSolutions);                              ///< Поиск завершен
    void error(const QString& error);                               ///< Ошибка при поиске
    void solutionPrinted(const QString& solutionText);              ///< Решение для вывода в консоль
    void allSolutionsFound(const std::vector<std::vector<int>>& solutions); ///< Все решения найдены
    void allSolutionsWithCostReady(const std::vector<SolutionWithCost>& solutions); ///< Решения с весами
    void sortingCompleted(int count, bool ascending);               ///< Сортировка завершена

private:
    /**
     *  Рекурсивный поиск всех решений
     *  orderIdx Индекс в логическом порядке столбцов (m_agentOrder)
     *  board Текущее состояние доски
     *  uniqueSolutions Множество для хранения уникальных решений
     *  solutionCount Счетчик найденных решений
     *  expectedCount Ожидаемое количество решений (для прогресса)
     */
    void findAllSolutions(int orderIdx, std::vector<int>& board,
                          std::set<std::vector<int>>& uniqueSolutions,
                          int& solutionCount, int expectedCount);

    /**
     *  Проверяет, безопасно ли поставить ферзя в указанную позицию
     *  col Столбец
     *  row Строка
     *  board Текущее состояние доски
     *  Возвращает true если позиция не атакуется другими ферзями
     */
    bool isSafe(int col, int row, const std::vector<int>& board) const;

    /**
     *  Проверяет совместимость цвета клетки с уже размещенными ферзями
     *  col Столбец
     *  row Строка
     *  board Текущее состояние доски
     *  Возвращает true если цвет совпадает со всеми размещенными ферзями
     */
    bool isColorCompatible(int col, int row, const std::vector<int>& board) const;

    QString formatSolution(const std::vector<int>& solution, int solutionNumber = 0) const;
    int getExpectedSolutionCount(int n) const;
    bool validateColorCompatibility(const std::vector<int>& solution) const;
    void calculateCostsForSolution(SolutionWithCost& solution) const;
    std::map<int, PositionColor> getColorsForSolution(const std::vector<int>& solution) const;

    /**
     *  Проверяет, совместимы ли фиксированные позиции друг с другом
     *  Возвращает true если фиксированные ферзи не атакуют друг друга
     */
    bool areFixedPositionsValid() const;

    /**
     *  Находит первый нефиксированный столбец в обычном порядке
     *  Используется для оптимизации
     */
    int getFirstNonFixedColumn() const;

    /**
     *  Проверяет, является ли доска валидным решением
     *  Учитывает атаки и цветовую совместимость
     */
    bool isValidSolution(const std::vector<int>& board) const;

    /**
     *  Обновляет логический порядок столбцов на основе приоритетов
     *  Столбцы с более высоким приоритетом (меньшее число) идут первыми
     *  Фиксированные позиции получают наивысший приоритет
     */
    void updateAgentOrder();

private:
    int m_boardSize;                                    ///< Размер доски
    std::vector<std::vector<int>> m_allSolutions;       ///< Все найденные решения
    std::atomic<bool> m_stopRequested;                  ///< Флаг остановки поиска
    std::atomic<bool> m_isSolving;                      ///< Флаг выполнения поиска

    KnowledgeBase* m_knowledgeBase;                     ///< База знаний
    std::vector<SolutionWithCost> m_solutionsWithCost;  ///< Решения с весами
    bool m_useKnowledgeBase;                            ///< Использовать ли БЗ

    std::vector<std::optional<int>> m_fixedPositions;   ///< Фиксированные позиции
    std::vector<int> m_agentOrder;                      ///< Логический порядок столбцов (по приоритетам)
    PriorityManager* m_priorityManager;                 ///< Менеджер приоритетов

    static const std::map<int, int> s_expectedSolutions; ///< Ожидаемое количество решений для N
};

#endif // QUEENSSOLVER_H