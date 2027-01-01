/**
 * @file i2c.c
 * @brief STM32 HAL I2C compatibility shim for libopencm3.
 *
 * Provides a minimal polling implementation of STM32F1 HAL I2C APIs
 * closely matching STMicroelectronics stm32f1xx_hal_i2c.c and RM0008.
 *
 * Only I2C_MEMADD_SIZE_8BIT is supported.
 *
 * Copyright (c) 2026, Eugene Shelkovin
 */

#include "i2c.h"
#include <libopencm3/cm3/cortex.h>

static inline void i2c_clear_addr(uint32_t i2c)
{
    (void)I2C_SR1(i2c);
    (void)I2C_SR2(i2c);
}

static inline void i2c_clear_af(uint32_t i2c)
{
    I2C_SR1(i2c) = (uint16_t)~I2C_SR1_AF;
}

static inline void i2c_clear_stopf(uint32_t i2c)
{
    (void)I2C_SR1(i2c);
    if (!(I2C_CR1(i2c) & (I2C_CR1_STOP | I2C_CR1_START | I2C_CR1_PEC))) {
        I2C_CR1(i2c) = I2C_CR1(i2c);
    }
}

static void i2c_wait_bus_free(uint32_t i2c)
{
    // Wait until BUSY is reset and any pending STOP/START/PEC is cleared by hardware
    // (RM0008 26.6.1: never write to I2C_CR1 while STOP, START or PEC is set).
    while (I2C_SR2(i2c) & I2C_SR2_BUSY) {}
    while (I2C_CR1(i2c) & (I2C_CR1_STOP | I2C_CR1_START | I2C_CR1_PEC)) {}
}

static void i2c_prepare_transfer(uint32_t i2c)
{
    i2c_wait_bus_free(i2c);

    // Ensure peripheral is enabled (matches HAL_I2C_*)
    if ((I2C_CR1(i2c) & I2C_CR1_PE) == 0U) {
        I2C_CR1(i2c) |= I2C_CR1_PE;
    }

    // Disable POS before starting a new transfer (matches HAL_I2C_*)
    i2c_nack_current(i2c);
}

static HAL_StatusTypeDef i2c_wait_master_addr(uint32_t i2c)
{
    // Matches HAL I2C_WaitOnMasterAddressFlagUntilTimeout
    while (!(I2C_SR1(i2c) & I2C_SR1_ADDR)) {
        if (I2C_SR1(i2c) & I2C_SR1_AF) {
            i2c_send_stop(i2c);
            i2c_clear_af(i2c);
            return HAL_ERROR;
        }
    }
    return HAL_OK;
}

static HAL_StatusTypeDef i2c_wait_txe(uint32_t i2c)
{
    // Matches HAL I2C_WaitOnTXEFlagUntilTimeout + STOP on AF
    while (!(I2C_SR1(i2c) & I2C_SR1_TxE)) {
        if (I2C_SR1(i2c) & I2C_SR1_AF) {
            i2c_clear_af(i2c);
            i2c_send_stop(i2c);
            return HAL_ERROR;
        }
    }
    return HAL_OK;
}

static HAL_StatusTypeDef i2c_wait_btf(uint32_t i2c)
{
    // Matches HAL I2C_WaitOnBTFFlagUntilTimeout + STOP on AF
    while (!(I2C_SR1(i2c) & I2C_SR1_BTF)) {
        if (I2C_SR1(i2c) & I2C_SR1_AF) {
            i2c_clear_af(i2c);
            i2c_send_stop(i2c);
            return HAL_ERROR;
        }
    }
    return HAL_OK;
}

static HAL_StatusTypeDef i2c_wait_rxne(uint32_t i2c)
{
    // Matches HAL I2C_WaitOnRXNEFlagUntilTimeout
    while (!(I2C_SR1(i2c) & I2C_SR1_RxNE)) {
        if (I2C_SR1(i2c) & I2C_SR1_STOPF) {
            i2c_clear_stopf(i2c);
            return HAL_ERROR;
        }
    }
    return HAL_OK;
}

static HAL_StatusTypeDef i2c_request_memory_write(uint32_t i2c, uint8_t addr_7bit, uint16_t MemAddress)
{
    // Matches HAL I2C_RequestMemoryWrite (8-bit memory address)
    i2c_send_start(i2c);
    while (!(I2C_SR1(i2c) & I2C_SR1_SB)) {}

    i2c_send_7bit_address(i2c, addr_7bit, I2C_WRITE);
    if (i2c_wait_master_addr(i2c) != HAL_OK) {
        return HAL_ERROR;
    }

    i2c_clear_addr(i2c);

    if (i2c_wait_txe(i2c) != HAL_OK) {
        return HAL_ERROR;
    }

    i2c_send_data(i2c, (uint8_t)MemAddress);

    return HAL_OK;
}

static HAL_StatusTypeDef i2c_request_memory_read(uint32_t i2c, uint8_t addr_7bit, uint16_t MemAddress)
{
    // Matches HAL I2C_RequestMemoryRead (8-bit memory address)
    i2c_enable_ack(i2c);

    i2c_send_start(i2c);
    while (!(I2C_SR1(i2c) & I2C_SR1_SB)) {}

    i2c_send_7bit_address(i2c, addr_7bit, I2C_WRITE);
    if (i2c_wait_master_addr(i2c) != HAL_OK) {
        return HAL_ERROR;
    }

    i2c_clear_addr(i2c);

    if (i2c_wait_txe(i2c) != HAL_OK) {
        return HAL_ERROR;
    }

    i2c_send_data(i2c, (uint8_t)MemAddress);

    if (i2c_wait_txe(i2c) != HAL_OK) {
        return HAL_ERROR;
    }

    // Generate Repeated START
    i2c_send_start(i2c);
    while (!(I2C_SR1(i2c) & I2C_SR1_SB)) {}

    i2c_send_7bit_address(i2c, addr_7bit, I2C_READ);
    if (i2c_wait_master_addr(i2c) != HAL_OK) {
        return HAL_ERROR;
    }

    return HAL_OK;
}

HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef* hi2c, uint16_t DevAddress, uint32_t Trials, uint32_t Timeout)
{
    (void)Timeout;

    uint32_t i2c = hi2c->instance;
    uint8_t addr_7bit = (uint8_t)(DevAddress >> 1);
    uint32_t trial = 0U;

    i2c_prepare_transfer(i2c);

    do {
        // Generate START condition
        i2c_send_start(i2c);
        while (!(I2C_SR1(i2c) & I2C_SR1_SB)) {}

        // Send 7-bit slave address with Write bit
        i2c_send_7bit_address(i2c, addr_7bit, I2C_WRITE);

        // Wait until ADDR (ACK) or AF (NACK) flag is set
        while (!(I2C_SR1(i2c) & (I2C_SR1_ADDR | I2C_SR1_AF))) {}

        if (I2C_SR1(i2c) & I2C_SR1_ADDR) {
            // Generate STOP condition before clearing ADDR (matches HAL)
            i2c_send_stop(i2c);
            i2c_clear_addr(i2c);

            // Wait until BUSY and STOP are cleared
            i2c_wait_bus_free(i2c);

            return HAL_OK;
        } else {
            // NACK: generate STOP and clear AF flag
            i2c_send_stop(i2c);
            i2c_clear_af(i2c);

            // Wait until BUSY and STOP are cleared before next trial
            i2c_wait_bus_free(i2c);
        }

        trial++;
    } while (trial < Trials);

    return HAL_ERROR;
}

HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef* hi2c, uint16_t DevAddress, uint16_t MemAddress,
    uint16_t MemAddSize, const uint8_t* pData, uint16_t Size, uint32_t Timeout)
{
    (void)MemAddSize;
    (void)Timeout;

    uint32_t i2c = hi2c->instance;
    uint8_t addr_7bit = (uint8_t)(DevAddress >> 1);
    uint16_t remaining = Size;
    uint16_t idx = 0U;

    i2c_prepare_transfer(i2c);

    if (i2c_request_memory_write(i2c, addr_7bit, MemAddress) != HAL_OK) {
        return HAL_ERROR;
    }

    while (remaining > 0U) {
        if (i2c_wait_txe(i2c) != HAL_OK) {
            return HAL_ERROR;
        }

        i2c_send_data(i2c, pData[idx++]);
        remaining--;

        if ((I2C_SR1(i2c) & I2C_SR1_BTF) && (remaining != 0U)) {
            i2c_send_data(i2c, pData[idx++]);
            remaining--;
        }
    }

    if (i2c_wait_btf(i2c) != HAL_OK) {
        return HAL_ERROR;
    }

    i2c_send_stop(i2c);

    return HAL_OK;
}

HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef* hi2c, uint16_t DevAddress, uint16_t MemAddress,
    uint16_t MemAddSize, uint8_t* pData, uint16_t Size, uint32_t Timeout)
{
    (void)MemAddSize;
    (void)Timeout;

    uint32_t i2c = hi2c->instance;
    uint8_t addr_7bit = (uint8_t)(DevAddress >> 1);
    uint16_t remaining = Size;
    uint16_t idx = 0U;

    i2c_prepare_transfer(i2c);

    if (i2c_request_memory_read(i2c, addr_7bit, MemAddress) != HAL_OK) {
        return HAL_ERROR;
    }

    // Configure ACK/POS and clear ADDR per RM0008 EV6_3 / HAL_I2C_Mem_Read
    if (remaining == 0U) {
        i2c_clear_addr(i2c);
        i2c_send_stop(i2c);
    } else if (remaining == 1U) {
        i2c_disable_ack(i2c);

        uint32_t primask = cm_mask_interrupts(1U);
        i2c_clear_addr(i2c);
        i2c_send_stop(i2c);
        (void)cm_mask_interrupts(primask);
    } else if (remaining == 2U) {
        i2c_nack_next(i2c);

        uint32_t primask = cm_mask_interrupts(1U);
        i2c_clear_addr(i2c);
        i2c_disable_ack(i2c);
        (void)cm_mask_interrupts(primask);
    } else {
        i2c_enable_ack(i2c);
        i2c_clear_addr(i2c);
    }

    // Receive loop matching HAL_I2C_Mem_Read (never write I2C_CR1 after STOP)
    while (remaining > 0U) {
        if (remaining <= 3U) {
            if (remaining == 1U) {
                if (i2c_wait_rxne(i2c) != HAL_OK) {
                    return HAL_ERROR;
                }
                pData[idx++] = (uint8_t)i2c_get_data(i2c);
                remaining--;
            } else if (remaining == 2U) {
                if (i2c_wait_btf(i2c) != HAL_OK) {
                    return HAL_ERROR;
                }

                uint32_t primask = cm_mask_interrupts(1U);
                i2c_send_stop(i2c);
                pData[idx++] = (uint8_t)i2c_get_data(i2c);
                (void)cm_mask_interrupts(primask);

                if (i2c_wait_rxne(i2c) != HAL_OK) {
                    return HAL_ERROR;
                }
                pData[idx++] = (uint8_t)i2c_get_data(i2c);
                remaining = 0U;
            } else {
                // remaining == 3U
                if (i2c_wait_btf(i2c) != HAL_OK) {
                    return HAL_ERROR;
                }

                i2c_disable_ack(i2c);

                uint32_t primask = cm_mask_interrupts(1U);
                pData[idx++] = (uint8_t)i2c_get_data(i2c);

                while (!(I2C_SR1(i2c) & I2C_SR1_BTF)) {
                    if (I2C_SR1(i2c) & I2C_SR1_AF) {
                        i2c_clear_af(i2c);
                        i2c_send_stop(i2c);
                        (void)cm_mask_interrupts(primask);
                        return HAL_ERROR;
                    }
                }

                i2c_send_stop(i2c);
                pData[idx++] = (uint8_t)i2c_get_data(i2c);
                (void)cm_mask_interrupts(primask);

                if (i2c_wait_rxne(i2c) != HAL_OK) {
                    return HAL_ERROR;
                }
                pData[idx++] = (uint8_t)i2c_get_data(i2c);
                remaining = 0U;
            }
        } else {
            if (i2c_wait_rxne(i2c) != HAL_OK) {
                return HAL_ERROR;
            }
            pData[idx++] = (uint8_t)i2c_get_data(i2c);
            remaining--;

            if (I2C_SR1(i2c) & I2C_SR1_BTF) {
                if (remaining == 3U) {
                    i2c_disable_ack(i2c);
                }
                pData[idx++] = (uint8_t)i2c_get_data(i2c);
                remaining--;
            }
        }
    }

    return HAL_OK;
}
