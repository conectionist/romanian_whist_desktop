#ifndef LIT_BUTTON_H
#define LIT_BUTTON_H

#include <QPushButton>
#include <QString>

// A QPushButton that knows when it looks lit, as the mock-up's do under :hover and
// :focus-visible: under the cursor, held down, or reached by Tab. Not merely
// focused: a sheet puts the keyboard on its default button itself.
class LitButton : public QPushButton
{
    Q_OBJECT

public:
    explicit LitButton(const QString& text, QWidget* parent = nullptr);

    [[nodiscard]] bool isLit() const;

protected:
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private:
    // Whether the keyboard came here by Tab, and has not left since.
    bool tabbedTo = false;
};

#endif
