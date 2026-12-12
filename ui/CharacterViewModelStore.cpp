// CharacterViewModel, the kept characters: opening one, and moving all of them to the current operations. The list, deleting and restoring are
// KeptCharacters' (ui/KeptCharacters.cpp).
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"

using namespace grimoire;

void CharacterViewModel::openStored(const QString& id) {
    if (!store_) return;
    const bool wasDrafting = drafting_;
    dropDraft();
    if (!wasDrafting && document_ && document_->id() == id.toStdString()) return;
    const auto text = store_->load(id.toStdString());
    if (!text) {
        message_ = QStringLiteral("That character is no longer on this computer.");
        emit changed();
        return;
    }
    auto parsed = CharacterDocument::parse(*text);
    if (!parsed.ok()) {
        message_ = QString::fromStdString(parsed.error);
        emit changed();
        return;
    }
    if (!show(std::move(*parsed.document))) return;
    clearHistory();
    message_ = QStringLiteral("Opened %1").arg(QString::fromStdString(document_->name()));
    persist();   // it is the most recent now
    emit changed();
}

void CharacterViewModel::moveKeptToCurrentOperations() {
    if (!store_) return;
    for (const auto& summary : store_->list()) {
        const auto text = store_->load(summary.id);
        if (!text) continue;
        auto parsed = CharacterDocument::parse(*text);
        if (parsed.ok() && moveToCurrentOperations(parsed.document->entity(), operationRegistry()))
            store_->rewriteDocument(summary.id, parsed.document->serialize());
    }
}
