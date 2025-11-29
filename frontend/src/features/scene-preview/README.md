# Scene Preview Feature

## Структура

```
scene-preview/
├── components/          # Переиспользуемые UI компоненты
│   ├── QualitySelector.tsx
│   ├── QualityBadges.tsx
│   └── index.ts
├── hooks/              # Кастомные хуки для логики
│   └── useStyleOptions.ts
├── utils/              # Утилиты и константы
│   ├── constants.ts
│   ├── helpers.ts
│   └── index.ts
├── types.ts            # TypeScript типы
├── index.ts            # Главный экспорт
└── README.md           # Документация
```

## Принципы

### DRY (Don't Repeat Yourself)
- Константы вынесены в `utils/constants.ts`
- Утилитарные функции в `utils/helpers.ts`
- Переиспользуемые компоненты в `components/`

### KISS (Keep It Simple, Stupid)
- Каждый компонент < 100 строк
- Одна ответственность на компонент
- Простые, понятные имена

### SOLID
- **S**ingle Responsibility: каждый модуль делает одно дело
- **O**pen/Closed: компоненты расширяемы через props
- **L**iskov Substitution: типы корректно наследуются
- **I**nterface Segregation: маленькие, специфичные интерфейсы
- **D**ependency Inversion: зависимости через props/hooks

## Использование

```tsx
import { QualitySelector, QualityBadges, useStyleOptions } from "@/features/scene-preview"

function MyComponent() {
  const styleOptions = useStyleOptions()
  const [selected, setSelected] = useState("standard")
  
  return (
    <QualitySelector 
      options={styleOptions}
      selected={selected}
      onSelect={setSelected}
    />
  )
}
```

## TODO: Дальнейший рефакторинг

### Компоненты для создания:
- [ ] `SceneHeader` - заголовок с метаданными сцены
- [ ] `ActionsBar` - панель с кнопками действий
- [ ] `SceneRating` - компонент оценки качества
- [ ] `GenerationGallery` - галерея изображений
- [ ] `GenerationHistory` - история генераций
- [ ] `ExportDialog` - модальное окно экспорта и истории job'ов
- [ ] `ShotTimeline` - таймлайн шотов (sidebar)
- [ ] `ShotPreview` - превью текущего шота
- [ ] `AuditHistory` - история изменений с табами

### Хуки для создания:
- [ ] `useSceneData` - загрузка данных сцены
- [ ] `useGenerations` - работа с генерациями
- [ ] `useSceneActions` - действия (regenerate, select, etc.)
- [ ] `useExportJobs` - работа с экспортом
- [ ] `useAuditHistory` - работа с историей изменений

## Best Practices

1. **Композиция над наследованием**
2. **Типизация всех props и return values**
3. **Мемоизация через useMemo/useCallback где нужно**
4. **Separation of Concerns: UI ≠ Business Logic**
5. **Accessibility: aria-labels, semantic HTML**
6. **Форматирование через Biome**
7. **Линтинг перед коммитом**
