#ifndef DISAMBIGUATION_TRANSLATOR_H
#define DISAMBIGUATION_TRANSLATOR_H

#include <QCoreApplication>
#include <QString>
#include <QTranslator>

// A translator that says which variant was asked for: a string translated with a disambiguation
// comes back as "[tag] source", so a test can see which of persontext::'s variants a sentence
// picked without a .qm file. Anything translated without one shows its English source.
class DisambiguationTranslator : public QTranslator
{
public:
    DisambiguationTranslator() { QCoreApplication::installTranslator(this); }

    // Removed with the object, so it cannot outlive its test case and turn the next one's text:
    // Catch2 runs cases in a random order.
    ~DisambiguationTranslator() override { QCoreApplication::removeTranslator(this); }

    DisambiguationTranslator(const DisambiguationTranslator&) = delete;
    DisambiguationTranslator& operator=(const DisambiguationTranslator&) = delete;

    QString translate(const char*, const char* sourceText, const char* disambiguation,
                      int) const override
    {
        if(disambiguation == nullptr || *disambiguation == '\0')
            return QString();

        // The tag is the disambiguation cut short, "about you, a woman" being "you woman": the
        // trick panel keeps each line to one row by shortening the name, and the whole
        // disambiguation would push "First to bid: You" past its column.
        QString tag = QString::fromUtf8(disambiguation);
        tag.remove(QStringLiteral("about ")).remove(QStringLiteral("a ")).remove(QLatin1Char(','));

        return QStringLiteral("[%1] %2").arg(tag, QString::fromUtf8(sourceText));
    }

    // Not empty, or Qt may treat it as a translator with nothing in it.
    bool isEmpty() const override { return false; }
};

#endif
