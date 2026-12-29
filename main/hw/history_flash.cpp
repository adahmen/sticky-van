#include "history_flash.h"

bool PartitionFlash::open()
{
    partition_ = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                          static_cast<esp_partition_subtype_t>(0x40), "verlauf");
    return partition_ != nullptr;
}

size_t PartitionFlash::size() const { return partition_ ? partition_->size : 0; }

bool PartitionFlash::read(size_t offset, void *data, size_t length)
{
    return esp_partition_read(partition_, offset, data, length) == ESP_OK;
}

bool PartitionFlash::write(size_t offset, const void *data, size_t length)
{
    return esp_partition_write(partition_, offset, data, length) == ESP_OK;
}

bool PartitionFlash::erase(size_t offset)
{
    return esp_partition_erase_range(partition_, offset, kSectorBytes) == ESP_OK;
}
