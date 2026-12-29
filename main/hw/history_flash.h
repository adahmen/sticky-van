// Die Partition "verlauf" als Speicher für den Verlauf.
#pragma once

#include "esp_partition.h"
#include "history/history.h"

class PartitionFlash : public HistoryFlash {
public:
    // false ohne Partition (alte Partitionstabelle).
    bool open();
    size_t size() const override;
    bool read(size_t offset, void *data, size_t length) override;
    bool write(size_t offset, const void *data, size_t length) override;
    bool erase(size_t offset) override;

private:
    const esp_partition_t *partition_ = nullptr;
};
