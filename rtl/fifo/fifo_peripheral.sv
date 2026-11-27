module fifo_peripheral #(
    parameter int unsigned DEPTH = 4
) (
    input logic clk, input logic reset, input logic req, input logic write_enable,
    input logic [7:0] address, input logic [31:0] write_data,
    output logic [31:0] read_data, output logic ready, output logic error
);
    `include "fifo_regs.svh"

    localparam int unsigned PTR_WIDTH = (DEPTH <= 2) ? 1 : $clog2(DEPTH);
    localparam logic [15:0] DEPTH_COUNT = 16'(DEPTH);
    localparam logic [PTR_WIDTH-1:0] LAST_POINTER = PTR_WIDTH'(DEPTH - 1);
    logic [31:0] storage [0:DEPTH-1];
    logic [PTR_WIDTH-1:0] read_pointer;
    logic [PTR_WIDTH-1:0] write_pointer;
    logic [15:0] count;
    logic empty;
    logic full;

    always_comb begin
        empty = (count == 0);
        full = (count == DEPTH_COUNT);
        ready = req;
        error = 1'b0;
        read_data = 32'b0;
        if (req) begin
            if (address[1:0] != 2'b00) error = 1'b1;
            else case (address)
                fifo_STATUS_OFFSET: begin
                    read_data = (empty ? fifo_STATUS_EMPTY_MASK : 32'b0) |
                                (full ? fifo_STATUS_FULL_MASK : 32'b0) |
                                (({16'b0, count} << 16) & fifo_STATUS_OCCUPANCY_MASK);
                    if (write_enable) error = 1'b1;
                end
                fifo_DATA_OFFSET: begin
                    if (write_enable && full) error = 1'b1;
                    else if (!write_enable && empty) error = 1'b1;
                    else if (!write_enable) read_data = storage[read_pointer];
                end
                default: error = 1'b1;
            endcase
        end
    end

    always_ff @(posedge clk) begin
        if (reset) begin
            read_pointer <= '0;
            write_pointer <= '0;
            count <= '0;
        end else if (req && ready && !error) begin
            if (write_enable && address == fifo_DATA_OFFSET) begin
                storage[write_pointer] <= write_data;
                if (write_pointer == LAST_POINTER) write_pointer <= '0;
                else write_pointer <= write_pointer + 1'b1;
                count <= count + 1'b1;
            end else if (!write_enable && address == fifo_DATA_OFFSET) begin
                if (read_pointer == LAST_POINTER) read_pointer <= '0;
                else read_pointer <= read_pointer + 1'b1;
                count <= count - 1'b1;
            end
        end
    end
endmodule
