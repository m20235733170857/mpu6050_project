#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <endian.h> 

#define FRAME_SIZE 24




int main() {
    int fd;
    uint8_t buffer[FRAME_SIZE];


    fd = open("/dev/iio:device0", O_RDONLY);
    if (fd < 0) {
        perror("Failed to open IIO device");
        return -1;
    }

    while (1){
        ssize_t bytes_read = read(fd, buffer, FRAME_SIZE);

        if(bytes_read == FRAME_SIZE) {
            int16_t accel_x = *(int16_t*)(&buffer[0]);
            int16_t accel_y = *(int16_t*)(&buffer[2]);
            int16_t accel_z = *(int16_t*)(&buffer[4]);
            int16_t gyro_x = *(int16_t*)(&buffer[6]);
            int16_t gyro_y = *(int16_t*)(&buffer[8]);
            int16_t gyro_z = *(int16_t*)(&buffer[10]);

            uint64_t timestamp = *(uint64_t *)(&buffer[16]);
            printf("Accel: X=%d, Y=%d, Z=%d | Gyro: X=%d, Y=%d, Z=%d | Timestamp: %lu\n",
                    accel_x, accel_y, accel_z, gyro_x, gyro_y, gyro_z, timestamp);
        } else {
            perror("AFailed to read a full frame");
            usleep(1000);
        }
    }
    
}